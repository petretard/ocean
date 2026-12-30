// DepthDots.cpp
#include "DepthDots.h"

#include "ocean/rendering/Utilities.h"
#include "ocean/platform/openxr/Utilities.h"

#include <android/log.h>
#include <cmath>

#define DD_TAG "DepthDots"
#define DD_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, DD_TAG, __VA_ARGS__)
#define DD_LOGI(...) __android_log_print(ANDROID_LOG_INFO,  DD_TAG, __VA_ARGS__)

using namespace Ocean;
using namespace Ocean::Rendering;

namespace {

PFN_xrCreateEnvironmentDepthProviderMETA pfnCreateProvider = nullptr;
PFN_xrDestroyEnvironmentDepthProviderMETA pfnDestroyProvider = nullptr;
PFN_xrStartEnvironmentDepthProviderMETA pfnStartProvider = nullptr;
PFN_xrStopEnvironmentDepthProviderMETA pfnStopProvider = nullptr;
PFN_xrCreateEnvironmentDepthSwapchainMETA pfnCreateSwapchain = nullptr;
PFN_xrDestroyEnvironmentDepthSwapchainMETA pfnDestroySwapchain = nullptr;
PFN_xrEnumerateEnvironmentDepthSwapchainImagesMETA pfnEnumerateImages = nullptr;
PFN_xrAcquireEnvironmentDepthImageMETA pfnAcquireImage = nullptr;

bool resolveExtensionFunctions(XrInstance instance) {
#define DD_RESOLVE(name) \
    if (XR_FAILED(xrGetInstanceProcAddr(instance, #name, (PFN_xrVoidFunction*)&pfn##name))) { \
        DD_LOGE("Failed to resolve " #name " - is XR_META_environment_depth in the enabled extension list?"); \
        return false; \
    }
    DD_RESOLVE(CreateEnvironmentDepthProviderMETA)
    DD_RESOLVE(DestroyEnvironmentDepthProviderMETA)
    DD_RESOLVE(StartEnvironmentDepthProviderMETA)
    DD_RESOLVE(StopEnvironmentDepthProviderMETA)
    DD_RESOLVE(CreateEnvironmentDepthSwapchainMETA)
    DD_RESOLVE(DestroyEnvironmentDepthSwapchainMETA)
    DD_RESOLVE(EnumerateEnvironmentDepthSwapchainImagesMETA)
    DD_RESOLVE(AcquireEnvironmentDepthImageMETA)
#undef DD_RESOLVE
    return true;
}

// Tiny GPU blit: samples both layers of the depth texture array at every
// grid cell, averages them, and writes the result as a plain color so it
// can be safely glReadPixels'd back (GLES restricts reading
// GL_DEPTH_COMPONENT textures directly, but sampling one as an ordinary
// texture - not as a framebuffer depth attachment - is completely normal
// and this is exactly that: a regular texture-sampling fragment shader).
const char* kBlitVertexShader = R"GLSL(#version 320 es
// Full-grid triangle covering the output viewport, no vertex buffer needed.
void main() {
    vec2 pos = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(pos * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";

const char* kBlitFragmentShader = R"GLSL(#version 320 es
precision highp float;
uniform sampler2DArray uDepthTex;
uniform vec2 uGridSize;
out vec4 fragColor;
void main() {
    vec2 uv = gl_FragCoord.xy / uGridSize;
    float left  = texture(uDepthTex, vec3(uv, 0.0)).r;
    float right = texture(uDepthTex, vec3(uv, 1.0)).r;
    float avg = (left + right) * 0.5;
    fragColor = vec4(avg, 0.0, 0.0, 1.0);
}
)GLSL";

GLuint compileShader(GLenum type, const char* source) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        DD_LOGE("Blit shader compile failed: %s", log);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

} // namespace

bool DepthDots_Init(DepthDotsState& state, Engine& engine,
                    const TransformRef& parent,
                    XrInstance xrInstance, XrSession xrSession) {
    if (!resolveExtensionFunctions(xrInstance)) {
        state.available = false;
        return false;
    }

    XrEnvironmentDepthProviderCreateInfoMETA providerInfo{};
    providerInfo.type = XR_TYPE_ENVIRONMENT_DEPTH_PROVIDER_CREATE_INFO_META;
    if (XR_FAILED(pfnCreateEnvironmentDepthProviderMETA(xrSession, &providerInfo, &state.provider))) {
        DD_LOGE("xrCreateEnvironmentDepthProviderMETA failed - check com.oculus.permission.USE_SCENE was granted");
        return false;
    }
    if (XR_FAILED(pfnStartEnvironmentDepthProviderMETA(state.provider))) {
        DD_LOGE("xrStartEnvironmentDepthProviderMETA failed");
        pfnDestroyEnvironmentDepthProviderMETA(state.provider);
        state.provider = XR_NULL_HANDLE;
        return false;
    }
    state.started = true;

    XrEnvironmentDepthSwapchainCreateInfoMETA swapchainInfo{};
    swapchainInfo.type = XR_TYPE_ENVIRONMENT_DEPTH_SWAPCHAIN_CREATE_INFO_META;
    if (XR_FAILED(pfnCreateEnvironmentDepthSwapchainMETA(state.provider, &swapchainInfo, &state.swapchain))) {
        DD_LOGE("xrCreateEnvironmentDepthSwapchainMETA failed");
        DepthDots_Shutdown(state);
        return false;
    }

    uint32_t imageCount = 0;
    pfnEnumerateEnvironmentDepthSwapchainImagesMETA(state.swapchain, 0, &imageCount, nullptr);
    if (imageCount == 0) {
        DD_LOGE("Depth swapchain reported zero images");
        DepthDots_Shutdown(state);
        return false;
    }
    std::vector<XrSwapchainImageOpenGLESKHR> images(imageCount);
    for (auto& img : images) img.type = XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR;
    pfnEnumerateEnvironmentDepthSwapchainImagesMETA(
        state.swapchain, imageCount, &imageCount,
        reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data()));
    state.depthTextureArray = images[0].image;

    // Blit pass setup
    GLuint vs = compileShader(GL_VERTEX_SHADER, kBlitVertexShader);
    GLuint fs = compileShader(GL_FRAGMENT_SHADER, kBlitFragmentShader);
    if (!vs || !fs) { DepthDots_Shutdown(state); return false; }
    state.blitProgram = glCreateProgram();
    glAttachShader(state.blitProgram, vs);
    glAttachShader(state.blitProgram, fs);
    glLinkProgram(state.blitProgram);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint linked = 0;
    glGetProgramiv(state.blitProgram, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[2048];
        glGetProgramInfoLog(state.blitProgram, sizeof(log), nullptr, log);
        DD_LOGE("Blit program link failed: %s", log);
        DepthDots_Shutdown(state);
        return false;
    }

    glGenVertexArrays(1, &state.blitVAO);

    glGenTextures(1, &state.blitColorTex);
    glBindTexture(GL_TEXTURE_2D, state.blitColorTex);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_R32F, OCEAN_DEPTH_GRID_W, OCEAN_DEPTH_GRID_H);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    glGenFramebuffers(1, &state.blitFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, state.blitFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, state.blitColorTex, 0);
    GLenum fboStatus = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (fboStatus != GL_FRAMEBUFFER_COMPLETE) {
        DD_LOGE("Blit FBO incomplete: 0x%x", fboStatus);
        DepthDots_Shutdown(state);
        return false;
    }

    state.readbackBuffer.resize(size_t(OCEAN_DEPTH_GRID_W) * OCEAN_DEPTH_GRID_H);

    // Ocean scene object - same helper this app already uses for createBox()/createText().
    PointsRef pointsRef;
    VertexSetRef vertexSetRef;
    TransformRef transformRef = Utilities::createPoints(
        engine, Vectors3(), RGBAColor(1.0f, 1.0f, 1.0f, 1.0f), Scalar(state.pointSizePx),
        RGBAColors(), nullptr, nullptr, &pointsRef, &vertexSetRef);

    if (!transformRef || !pointsRef || !vertexSetRef) {
        DD_LOGE("Rendering::Utilities::createPoints failed");
        DepthDots_Shutdown(state);
        return false;
    }

    parent->addChild(transformRef);
    state.transform = std::move(transformRef);
    state.points = std::move(pointsRef);
    state.vertexSet = std::move(vertexSetRef);

    state.available = true;
    DD_LOGI("DepthDots initialized: depth texture array id=%u", state.depthTextureArray);
    return true;
}

void DepthDots_Update(DepthDotsState& state, XrSession /*xrSession*/, XrSpace baseSpace, XrTime displayTime) {
    if (!state.available) return;

    XrEnvironmentDepthImageAcquireInfoMETA acquireInfo{};
    acquireInfo.type = XR_TYPE_ENVIRONMENT_DEPTH_IMAGE_ACQUIRE_INFO_META;
    acquireInfo.space = baseSpace; // same reference space the rest of the app's world content uses
    acquireInfo.displayTime = displayTime;

    XrEnvironmentDepthImageViewMETA views[2]{};
    views[0].type = XR_TYPE_ENVIRONMENT_DEPTH_IMAGE_VIEW_META;
    views[1].type = XR_TYPE_ENVIRONMENT_DEPTH_IMAGE_VIEW_META;

    XrEnvironmentDepthImageMETA depthImage{};
    depthImage.type = XR_TYPE_ENVIRONMENT_DEPTH_IMAGE_META;
    depthImage.viewCount = 2;
    depthImage.views = views;

    if (XR_FAILED(pfnAcquireEnvironmentDepthImageMETA(state.provider, &acquireInfo, &depthImage))) {
        return; // no fresh depth frame this tick - leave the existing points as-is
    }
    state.lastNearZ = depthImage.nearZ;
    state.lastFarZ = depthImage.farZ;

    // GPU blit: both layers -> averaged plain-color texture
    GLint previousViewport[4];
    glGetIntegerv(GL_VIEWPORT, previousViewport);
    GLint previousFBO = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFBO);

    glBindFramebuffer(GL_FRAMEBUFFER, state.blitFBO);
    glViewport(0, 0, OCEAN_DEPTH_GRID_W, OCEAN_DEPTH_GRID_H);
    glUseProgram(state.blitProgram);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, state.depthTextureArray);
    glUniform1i(glGetUniformLocation(state.blitProgram, "uDepthTex"), 0);
    glUniform2f(glGetUniformLocation(state.blitProgram, "uGridSize"),
                float(OCEAN_DEPTH_GRID_W), float(OCEAN_DEPTH_GRID_H));
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glBindVertexArray(state.blitVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);

    glReadPixels(0, 0, OCEAN_DEPTH_GRID_W, OCEAN_DEPTH_GRID_H, GL_RED, GL_FLOAT,
                 state.readbackBuffer.data());

    glBindFramebuffer(GL_FRAMEBUFFER, GLuint(previousFBO));
    glViewport(previousViewport[0], previousViewport[1], previousViewport[2], previousViewport[3]);

    // CPU: decode raw depth -> meters -> 3D position (view-local to the left
    // eye's pose) + color, skipping anything with no valid reading.
    const float tanL = tanf(views[0].fov.angleLeft);
    const float tanR = tanf(views[0].fov.angleRight);
    const float tanU = tanf(views[0].fov.angleUp);
    const float tanD = tanf(views[0].fov.angleDown);

    Vectors3 positions;
    RGBAColors colors;
    positions.reserve(state.readbackBuffer.size());
    colors.reserve(state.readbackBuffer.size());

    for (int y = 0; y < OCEAN_DEPTH_GRID_H; ++y) {
        for (int x = 0; x < OCEAN_DEPTH_GRID_W; ++x) {
            const float raw = state.readbackBuffer[size_t(y) * OCEAN_DEPTH_GRID_W + x];
            if (raw <= 0.0f) continue;

            const float depthMeters = state.lastNearZ + raw * (state.lastFarZ - state.lastNearZ);
            if (depthMeters > state.maxValidDepthM) continue;

            const float u = (x + 0.5f) / float(OCEAN_DEPTH_GRID_W);
            const float v = (y + 0.5f) / float(OCEAN_DEPTH_GRID_H);
            const float ndcX = tanL + (tanR - tanL) * u;
            const float ndcY = tanD + (tanU - tanD) * v; // image row 0 = top

            positions.emplace_back(Scalar(ndcX * depthMeters), Scalar(ndcY * depthMeters), Scalar(-depthMeters));

            const float t = std::fmax(0.0f, std::fmin(1.0f,
                (depthMeters - state.closeMeters) / std::fmax(0.001f, state.farMeters - state.closeMeters)));

            float r, g, b;
            if (t < 0.33f) {
                const float f = t / 0.33f;
                r = 1.0f;                g = 0.1f + f * 0.75f;  b = 0.1f;
            } else if (t < 0.66f) {
                const float f = (t - 0.33f) / 0.33f;
                r = 1.0f - f * 0.9f;      g = 0.85f + f * 0.05f; b = 0.1f + f * 0.8f;
            } else {
                const float f = (t - 0.66f) / 0.34f;
                r = 0.1f;                 g = 0.9f - f * 0.6f;   b = 0.9f + f * 0.1f;
            }
            colors.emplace_back(r, g, b, state.dotAlpha);
        }
    }

    state.vertexSet->setVertices(positions);
    state.vertexSet->setColors(colors);
    state.points->setIndices((unsigned int)(positions.size()));
    state.points->setPointSize(Scalar(state.pointSizePx));

    // Head-lock: position the whole point cloud at the depth sensor's own
    // pose for this frame, in the same base/world space the rest of the
    // app's content uses - no separate head-tracking query needed.
    state.transform->setTransformation(
        Platform::OpenXR::Utilities::toHomogenousMatrix4<Scalar>(views[0].pose));
}

void DepthDots_Shutdown(DepthDotsState& state) {
    state.vertexSet.release();
    state.points.release();
    state.transform.release();

    if (state.blitFBO) { glDeleteFramebuffers(1, &state.blitFBO); state.blitFBO = 0; }
    if (state.blitColorTex) { glDeleteTextures(1, &state.blitColorTex); state.blitColorTex = 0; }
    if (state.blitVAO) { glDeleteVertexArrays(1, &state.blitVAO); state.blitVAO = 0; }
    if (state.blitProgram) { glDeleteProgram(state.blitProgram); state.blitProgram = 0; }

    if (state.swapchain) {
        pfnDestroyEnvironmentDepthSwapchainMETA(state.swapchain);
        state.swapchain = XR_NULL_HANDLE;
    }
    if (state.started && state.provider) {
        pfnStopEnvironmentDepthProviderMETA(state.provider);
        state.started = false;
    }
    if (state.provider) {
        pfnDestroyEnvironmentDepthProviderMETA(state.provider);
        state.provider = XR_NULL_HANDLE;
    }
    state.available = false;
}
