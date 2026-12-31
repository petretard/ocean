// DepthDots.h
//
// Dense depth dot cloud from the official XR_META_environment_depth API,
// red (close) <-> blue (far), shown as a head-locked point cloud sitting
// correctly among the rest of the scene so passthrough stays fully visible
// around and behind it.
//
// See DepthDots.cpp for the full design notes (why it's built this way).

#pragma once

#include "ocean/rendering/Engine.h"
#include "ocean/rendering/Transform.h"
#include "ocean/rendering/Points.h"
#include "ocean/rendering/VertexSet.h"

#include <openxr/openxr.h>
#include <GLES3/gl32.h>

#include <vector>

#define OCEAN_DEPTH_GRID_W 320
#define OCEAN_DEPTH_GRID_H 320

struct DepthDotsState {
    // OpenXR depth provider
    XrEnvironmentDepthProviderMETA provider = XR_NULL_HANDLE;
    XrEnvironmentDepthSwapchainMETA swapchain = XR_NULL_HANDLE;
    std::vector<GLuint> depthTextureImages; // every enumerated swapchain image; pick by swapchainIndex each frame
    bool started = false;
    bool available = false; // false if extension/permission/init failed - everything else stays inert

    // One-shot GL blit: samples the depth texture array (both layers,
    // averaged) into a plain R32F color texture we can safely glReadPixels,
    // sidestepping GLES's restrictions on reading GL_DEPTH_COMPONENT
    // textures directly.
    GLuint blitProgram = 0;
    GLuint blitFBO = 0;
    GLuint blitColorTex = 0;
    GLuint blitVAO = 0; // single full-grid triangle, no vertex data needed
    std::vector<float> readbackBuffer; // OCEAN_DEPTH_GRID_W * OCEAN_DEPTH_GRID_H

    // Ocean scene objects (built once in Init, updated per frame in Update)
    Ocean::Rendering::TransformRef transform; // head-locked parent, re-posed every frame
    Ocean::Rendering::PointsRef points;
    Ocean::Rendering::VertexSetRef vertexSet;

    // Last depth frame's near/far (meters), needed to decode raw [0,1] values
    float lastNearZ = 0.1f;
    float lastFarZ = 6.0f;

    // Tuning
    float closeMeters = 0.3f;
    float farMeters = 4.0f;
    float maxValidDepthM = 5.5f;
    float pointSizePx = 6.0f;
    float dotAlpha = 0.85f;
};

// Call from onFramebufferInitialized(), after engine_ and renderingTransform_
// exist and passthrough has been started. Adds the point-cloud node as a
// child of `parent` (pass renderingTransform_). Returns false if the
// extension/permission isn't available or GL setup fails - caller should
// just stop calling DepthDots_Update for the rest of the session; nothing
// else in the app is affected.
bool DepthDots_Init(DepthDotsState& state, Ocean::Rendering::Engine& engine,
                    const Ocean::Rendering::TransformRef& parent,
                    XrInstance xrInstance, XrSession xrSession);

// Call once per frame from onPreRender(), before the switch statement.
// xrSession: same session passed to Init. baseSpace: pass this class's own
// baseSpace() - same reference space the rest of the scene's world content
// uses, so the point cloud lines up with everything else without needing a
// separate head-tracking query. displayTime: xrPredictedDisplayTime from
// onPreRender's parameters.
void DepthDots_Update(DepthDotsState& state, XrSession xrSession, XrSpace baseSpace, XrTime displayTime);

// Call from onFramebufferReleasing(), before the scene is cleared.
void DepthDots_Shutdown(DepthDotsState& state);
