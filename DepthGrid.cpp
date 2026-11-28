/*
 * Depth grid helper for the ExternalCamera demo (custom addition).
 */

#include "application/ocean/demo/media/externalcamera/quest/DepthGrid.h"

#include "ocean/platform/openxr/Utilities.h"

#include "ocean/rendering/glescenegraph/GLESVertexSet.h"
#include "ocean/rendering/glescenegraph/GLESTriangles.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace Ocean;

bool DepthGrid::initialize(const XrInstance xrInstance, const XrSession xrSession)
{
	ocean_assert(xrInstance != XR_NULL_HANDLE && xrSession != XR_NULL_HANDLE);

	release();

	xrInstance_ = xrInstance;

	bool allSucceeded = true;

	allSucceeded = initializeFunctionPointer(xrInstance, "xrCreateEnvironmentDepthProviderMETA", xrCreateEnvironmentDepthProviderMETA_) && allSucceeded;
	allSucceeded = initializeFunctionPointer(xrInstance, "xrDestroyEnvironmentDepthProviderMETA", xrDestroyEnvironmentDepthProviderMETA_) && allSucceeded;
	allSucceeded = initializeFunctionPointer(xrInstance, "xrStartEnvironmentDepthProviderMETA", xrStartEnvironmentDepthProviderMETA_) && allSucceeded;
	allSucceeded = initializeFunctionPointer(xrInstance, "xrStopEnvironmentDepthProviderMETA", xrStopEnvironmentDepthProviderMETA_) && allSucceeded;
	allSucceeded = initializeFunctionPointer(xrInstance, "xrCreateEnvironmentDepthSwapchainMETA", xrCreateEnvironmentDepthSwapchainMETA_) && allSucceeded;
	allSucceeded = initializeFunctionPointer(xrInstance, "xrDestroyEnvironmentDepthSwapchainMETA", xrDestroyEnvironmentDepthSwapchainMETA_) && allSucceeded;
	allSucceeded = initializeFunctionPointer(xrInstance, "xrEnumerateEnvironmentDepthSwapchainImagesMETA", xrEnumerateEnvironmentDepthSwapchainImagesMETA_) && allSucceeded;
	allSucceeded = initializeFunctionPointer(xrInstance, "xrGetEnvironmentDepthSwapchainStateMETA", xrGetEnvironmentDepthSwapchainStateMETA_) && allSucceeded;
	allSucceeded = initializeFunctionPointer(xrInstance, "xrAcquireEnvironmentDepthImageMETA", xrAcquireEnvironmentDepthImageMETA_) && allSucceeded;

	if (!allSucceeded)
	{
		Log::error() << "DepthGrid: Failed to load the OpenXR depth functions";
		return false;
	}

	constexpr XrEnvironmentDepthProviderCreateFlagsMETA createFlags = 0;
	const XrEnvironmentDepthProviderCreateInfoMETA providerInfo{XR_TYPE_ENVIRONMENT_DEPTH_PROVIDER_CREATE_INFO_META, nullptr, createFlags};

	XrResult xrResult = xrCreateEnvironmentDepthProviderMETA_(xrSession, &providerInfo, &xrEnvironmentDepthProvider_);

	if (xrResult != XR_SUCCESS)
	{
		Log::error() << "DepthGrid: Failed to create depth provider: " << Platform::OpenXR::Utilities::translateResult(xrInstance_, xrResult);
		return false;
	}

	const XrEnvironmentDepthSwapchainCreateInfoMETA swapChainCreateInfo{XR_TYPE_ENVIRONMENT_DEPTH_SWAPCHAIN_CREATE_INFO_META, nullptr, 0u};

	xrResult = xrCreateEnvironmentDepthSwapchainMETA_(xrEnvironmentDepthProvider_, &swapChainCreateInfo, &xrEnvironmentDepthSwapchain_);

	if (xrResult != XR_SUCCESS)
	{
		Log::error() << "DepthGrid: Failed to create depth swapchain: " << Platform::OpenXR::Utilities::translateResult(xrInstance_, xrResult);
		return false;
	}

	xrEnvironmentDepthSwapchainState_ = {XR_TYPE_ENVIRONMENT_DEPTH_SWAPCHAIN_STATE_META};

	xrResult = xrGetEnvironmentDepthSwapchainStateMETA_(xrEnvironmentDepthSwapchain_, &xrEnvironmentDepthSwapchainState_);

	if (xrResult != XR_SUCCESS)
	{
		Log::error() << "DepthGrid: Failed to get depth swapchain state: " << Platform::OpenXR::Utilities::translateResult(xrInstance_, xrResult);
		return false;
	}

	Log::info() << "DepthGrid: Depth swapchain " << xrEnvironmentDepthSwapchainState_.width << "x" << xrEnvironmentDepthSwapchainState_.height;

	uint32_t imageCountOutput = 0u;
	xrResult = xrEnumerateEnvironmentDepthSwapchainImagesMETA_(xrEnvironmentDepthSwapchain_, 0u, &imageCountOutput, nullptr);

	if (xrResult != XR_SUCCESS || imageCountOutput == 0u)
	{
		Log::error() << "DepthGrid: Failed to enumerate depth swapchain images";
		return false;
	}

	swapChainImages_.clear();
	swapChainImages_.resize(imageCountOutput, {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR});

	imageCountOutput = 0u;
	xrResult = xrEnumerateEnvironmentDepthSwapchainImagesMETA_(xrEnvironmentDepthSwapchain_, uint32_t(swapChainImages_.size()), &imageCountOutput, (XrSwapchainImageBaseHeader*)(swapChainImages_.data()));

	if (xrResult != XR_SUCCESS)
	{
		Log::error() << "DepthGrid: Failed to get depth swapchain images: " << Platform::OpenXR::Utilities::translateResult(xrInstance_, xrResult);
		return false;
	}

	xrResult = xrStartEnvironmentDepthProviderMETA_(xrEnvironmentDepthProvider_);

	if (xrResult != XR_SUCCESS)
	{
		Log::error() << "DepthGrid: Failed to start depth provider (permission granted?): " << Platform::OpenXR::Utilities::translateResult(xrInstance_, xrResult);
		return false;
	}

	isRunning_ = true;

	Log::info() << "DepthGrid: Depth provider started";

	return true;
}

void DepthGrid::release()
{
	if (isRunning_ && xrStopEnvironmentDepthProviderMETA_ != nullptr)
	{
		xrStopEnvironmentDepthProviderMETA_(xrEnvironmentDepthProvider_);
	}

	isRunning_ = false;

	if (xrEnvironmentDepthSwapchain_ != XR_NULL_HANDLE && xrDestroyEnvironmentDepthSwapchainMETA_ != nullptr)
	{
		xrDestroyEnvironmentDepthSwapchainMETA_(xrEnvironmentDepthSwapchain_);
	}

	xrEnvironmentDepthSwapchain_ = XR_NULL_HANDLE;

	if (xrEnvironmentDepthProvider_ != XR_NULL_HANDLE && xrDestroyEnvironmentDepthProviderMETA_ != nullptr)
	{
		xrDestroyEnvironmentDepthProviderMETA_(xrEnvironmentDepthProvider_);
	}

	xrEnvironmentDepthProvider_ = XR_NULL_HANDLE;

	swapChainImages_.clear();
	depthFrame_.release();

	xrCreateEnvironmentDepthProviderMETA_ = nullptr;
	xrDestroyEnvironmentDepthProviderMETA_ = nullptr;
	xrStartEnvironmentDepthProviderMETA_ = nullptr;
	xrStopEnvironmentDepthProviderMETA_ = nullptr;
	xrCreateEnvironmentDepthSwapchainMETA_ = nullptr;
	xrDestroyEnvironmentDepthSwapchainMETA_ = nullptr;
	xrEnumerateEnvironmentDepthSwapchainImagesMETA_ = nullptr;
	xrGetEnvironmentDepthSwapchainStateMETA_ = nullptr;
	xrAcquireEnvironmentDepthImageMETA_ = nullptr;
}

bool DepthGrid::update(const Rendering::EngineRef& engine, const XrSpace xrBaseSpace, const XrTime xrTime)
{
	if (!isRunning_)
	{
		return false;
	}

	const XrEnvironmentDepthImageAcquireInfoMETA acquireInfo{XR_TYPE_ENVIRONMENT_DEPTH_IMAGE_ACQUIRE_INFO_META, nullptr, xrBaseSpace, xrTime};

	XrEnvironmentDepthImageMETA depthImage{XR_TYPE_ENVIRONMENT_DEPTH_IMAGE_META};
	depthImage.views[0] = {XR_TYPE_ENVIRONMENT_DEPTH_IMAGE_VIEW_META};
	depthImage.views[1] = {XR_TYPE_ENVIRONMENT_DEPTH_IMAGE_VIEW_META};

	const XrResult xrResult = xrAcquireEnvironmentDepthImageMETA_(xrEnvironmentDepthProvider_, &acquireInfo, &depthImage);

	if (xrResult == XR_ENVIRONMENT_DEPTH_NOT_AVAILABLE_META)
	{
		return false;
	}

	if (xrResult != XR_SUCCESS)
	{
		Log::error() << "DepthGrid: Failed to acquire depth image: " << Platform::OpenXR::Utilities::translateResult(xrInstance_, xrResult);
		return false;
	}

	if (depthImage.swapchainIndex >= swapChainImages_.size() || swapChainImages_[depthImage.swapchainIndex].image == 0u)
	{
		return false;
	}

	nearZ_ = depthImage.nearZ;
	farZ_ = depthImage.farZ;

	const XrFovf& fov = depthImage.views[0].fov;

	tanLeft_ = std::tan(fov.angleLeft);
	tanRight_ = std::tan(fov.angleRight);
	tanUp_ = std::tan(fov.angleUp);
	tanDown_ = std::tan(fov.angleDown);

	return extract(engine, swapChainImages_[depthImage.swapchainIndex].image, xrEnvironmentDepthSwapchainState_.width, xrEnvironmentDepthSwapchainState_.height);
}

// BEGIN-GRID-LOGIC

float DepthGrid::rawDepthAt(const float tanX, const float tanY, const int offsetX, const int offsetY) const
{
	if (!depthFrame_.isValid())
	{
		return -1.0f;
	}

	const float horizontalRange = tanRight_ - tanLeft_;
	const float verticalRange = tanUp_ - tanDown_;

	if (std::fabs(horizontalRange) < 1e-6f || std::fabs(verticalRange) < 1e-6f)
	{
		return -1.0f;
	}

	const float u = (tanX - tanLeft_) / horizontalRange;
	const float vUp = (tanY - tanDown_) / verticalRange; // 0 at the bottom, 1 at the top

	if (u < 0.0f || u > 1.0f || vUp < 0.0f || vUp > 1.0f)
	{
		return -1.0f;
	}

	const int width = int(depthFrame_.width());
	const int height = int(depthFrame_.height());

	const float vRow = depthFrame_.pixelOrigin() == FrameType::ORIGIN_LOWER_LEFT ? vUp : 1.0f - vUp;

	const int x = std::min(width - 1, std::max(0, int(u * float(width)) + offsetX));
	const int y = std::min(height - 1, std::max(0, int(vRow * float(height)) + offsetY));

	return depthFrame_.constrow<float>((unsigned int)(y))[x];
}

float DepthGrid::rawDepthToMeters(const float rawDepth) const
{
	if (!(rawDepth > 0.0001f))
	{
		return -1.0f;
	}

	// assumption: reversed-Z depth buffer (near plane = 1, far plane = 0), the far plane may be infinity

	float meters = 0.0f;

	if (std::isfinite(farZ_) && farZ_ > nearZ_)
	{
		meters = (nearZ_ * farZ_) / (rawDepth * (farZ_ - nearZ_) + nearZ_);
	}
	else
	{
		meters = nearZ_ / rawDepth;
	}

	if (!(meters >= 0.05f && meters <= 20.0f))
	{
		return -1.0f;
	}

	return meters;
}

float DepthGrid::distanceForRay(const float tanX, const float tanY) const
{
	constexpr int spread = 3;

	const int offsets[5][2] = {{0, 0}, {-spread, 0}, {spread, 0}, {0, -spread}, {0, spread}};

	float values[5];
	size_t count = 0;

	for (const int* offset : offsets)
	{
		const float raw = rawDepthAt(tanX, tanY, offset[0], offset[1]);

		if (raw >= 0.0f)
		{
			const float meters = rawDepthToMeters(raw);

			if (meters >= 0.0f)
			{
				values[count++] = meters;
			}
		}
	}

	if (count == 0)
	{
		return -1.0f;
	}

	std::sort(values, values + count);

	return values[count / 2]; // median
}

static void distanceToColor(const float distance, uint8_t& red, uint8_t& green, uint8_t& blue)
{
	// 0.3 meters (red) ... 4 meters (blue)

	const float t = std::min(1.0f, std::max(0.0f, (distance - 0.3f) / (4.0f - 0.3f)));

	const float h = t * 4.0f; // hue 0 - 240 degrees in steps of 60 degrees
	const int i = int(h);
	const float f = h - float(i);

	float r = 0.0f;
	float g = 0.0f;
	float b = 0.0f;

	switch (i)
	{
		case 0: r = 1.0f; g = f; b = 0.0f; break;
		case 1: r = 1.0f - f; g = 1.0f; b = 0.0f; break;
		case 2: r = 0.0f; g = 1.0f; b = f; break;
		case 3: r = 0.0f; g = 1.0f - f; b = 1.0f; break;
		default: r = 0.0f; g = 0.0f; b = 1.0f; break;
	}

	red = uint8_t(r * 255.0f);
	green = uint8_t(g * 255.0f);
	blue = uint8_t(b * 255.0f);
}

Frame DepthGrid::createGridFrame(const bool windowVisible, const HomogenousMatrix4& window_T_device, const Scalar windowAspectRatio, std::string& info) const
{
	if (!depthFrame_.isValid())
	{
		return Frame();
	}

	constexpr unsigned int columns = 32u;
	constexpr unsigned int rows = 24u;
	constexpr unsigned int cellSize = 16u;
	constexpr unsigned int lineWidth = 1u;

	constexpr unsigned int imageWidth = columns * cellSize;
	constexpr unsigned int imageHeight = rows * cellSize;

	struct CellColor
	{
		uint8_t red_, green_, blue_, alpha_;
	};

	std::vector<CellColor> cellColors(columns * rows);

	float nearest = -1.0f;

	for (unsigned int row = 0u; row < rows; ++row)
	{
		for (unsigned int column = 0u; column < columns; ++column)
		{
			const float tanX = (((float(column) + 0.5f) / float(columns)) * 2.0f - 1.0f) * tanHalfFovX_;
			const float tanY = (1.0f - ((float(row) + 0.5f) / float(rows)) * 2.0f) * tanHalfFovY_;

			CellColor& cellColor = cellColors[row * columns + column];

			bool isOverWindow = false;

			if (windowVisible)
			{
				const Vector3 origin = window_T_device * Vector3(0, 0, 0);
				const Vector3 direction = window_T_device * Vector3(Scalar(tanX), Scalar(tanY), Scalar(-1)) - origin;

				if (std::fabs(float(direction.z())) > 1e-6f)
				{
					const Scalar t = -origin.z() / direction.z();

					if (t > Scalar(0))
					{
						const Vector3 hit = origin + direction * t;

						isOverWindow = std::fabs(float(hit.x())) <= float(windowAspectRatio) * 0.5f && std::fabs(float(hit.y())) <= 0.5f;
					}
				}
			}

			const unsigned int alpha = isOverWindow ? windowLineAlpha_ : 255u;

			const float distance = distanceForRay(tanX, tanY);

			if (distance >= 0.0f)
			{
				distanceToColor(distance, cellColor.red_, cellColor.green_, cellColor.blue_);
				cellColor.alpha_ = uint8_t(alpha);

				if (nearest < 0.0f || distance < nearest)
				{
					nearest = distance;
				}
			}
			else
			{
				// no valid depth: gray, more transparent
				cellColor.red_ = 150u;
				cellColor.green_ = 150u;
				cellColor.blue_ = 150u;
				cellColor.alpha_ = uint8_t(alpha / 2u);
			}
		}
	}

	Frame gridFrame(FrameType(imageWidth, imageHeight, FrameType::FORMAT_RGBA32, FrameType::ORIGIN_UPPER_LEFT));

	for (unsigned int y = 0u; y < imageHeight; ++y)
	{
		uint8_t* row = gridFrame.row<uint8_t>(y);

		const unsigned int cellRow = y / cellSize;
		const bool isHorizontalLine = (y % cellSize) < lineWidth;

		for (unsigned int x = 0u; x < imageWidth; ++x)
		{
			uint8_t* pixel = row + x * 4u;

			if (isHorizontalLine || (x % cellSize) < lineWidth)
			{
				const CellColor& cellColor = cellColors[cellRow * columns + x / cellSize];

				pixel[0] = cellColor.red_;
				pixel[1] = cellColor.green_;
				pixel[2] = cellColor.blue_;
				pixel[3] = cellColor.alpha_;
			}
			else
			{
				pixel[0] = 0u;
				pixel[1] = 0u;
				pixel[2] = 0u;
				pixel[3] = 0u;
			}
		}
	}

	const float centerDistance = distanceForRay(0.0f, 0.0f);
	const float centerRaw = rawDepthAt(0.0f, 0.0f);

	char buffer[160];

	if (centerDistance >= 0.0f)
	{
		std::snprintf(buffer, sizeof(buffer), " Center %.2f m (raw %.3f)   Nearest %.2f m ", centerDistance, centerRaw, nearest);
	}
	else
	{
		std::snprintf(buffer, sizeof(buffer), " Center: no depth (raw %.3f)   Nearest %.2f m ", centerRaw, nearest);
	}

	info = buffer;

	return gridFrame;
}

// END-GRID-LOGIC

bool DepthGrid::extract(const Rendering::EngineRef& engine, const GLuint depthTexture, const uint32_t width, const uint32_t height)
{
	ocean_assert(depthTexture != 0u);
	ocean_assert(width != 0u && height != 0u);

	if (!textureFramebuffer_)
	{
		textureFramebuffer_ = engine->factory().createTextureFramebuffer();
	}

	// the full depth image is large (about 2000x2000), we only need a coarse version for the grid
	constexpr uint32_t downscale = 8u;

	const uint32_t targetWidth = std::max(1u, width / downscale);
	const uint32_t targetHeight = std::max(1u, height / downscale);

	if (!textureFramebuffer_->setPixelFormat(FrameType::FORMAT_F32) || !textureFramebuffer_->resize(targetWidth, targetHeight))
	{
		return false;
	}

	if (!shaderProgram_)
	{
		shaderProgram_ = engine->factory().createShaderProgram();

		static const char* partPlatform =
				R"SHADER(#version 300 es
					#define OCEAN_LOWP lowp
					#define OCEAN_HIGHP highp
				)SHADER";

		static const char* programVertexShader =
			R"SHADER(
				in vec4 aVertex;
				in vec4 aTextureCoordinate;
				out OCEAN_HIGHP vec2 vTextureCoordinate;

				void main(void)
				{
					gl_Position = aVertex;
					vTextureCoordinate = aTextureCoordinate.xy;
				}
			)SHADER";

		static const char* programFragmentShader =
			R"SHADER(
				in OCEAN_HIGHP vec2 vTextureCoordinate;
				uniform sampler2DArray primaryTexture;
				uniform int primaryTextureIndex;
				out OCEAN_HIGHP float fragColor;

				void main()
				{
					fragColor = texture(primaryTexture, vec3(vTextureCoordinate, float(primaryTextureIndex))).r;
				}
			)SHADER";

		const std::vector<const char*> vertexShader = {partPlatform, programVertexShader};

		std::string errorMessage;
		if (!shaderProgram_->setShader(Rendering::ShaderProgram::SL_GLSL, vertexShader, {partPlatform, programFragmentShader}, errorMessage))
		{
			Log::error() << "DepthGrid: Failed to create shader program: " << errorMessage;

			shaderProgram_.release();
			return false;
		}

		vertexSet_ = engine->factory().createVertexSet();

		const Vectors3 vertices =
		{
			Vector3(-1, 1, 0),
			Vector3(-1, -1, 0),
			Vector3(1, -1, 0),
			Vector3(1, 1, 0)
		};

		const Vectors2 textureCoordinates =
		{
			Vector2(0, 1),
			Vector2(0, 0),
			Vector2(1, 0),
			Vector2(1, 1)
		};

		vertexSet_->setVertices(vertices);
		vertexSet_->setTextureCoordinates(textureCoordinates, 0u);

		triangles_ = engine->factory().createTriangles();

		const Rendering::TriangleFaces triangleFaces =
		{
			Rendering::TriangleFace(0u, 1u, 2u),
			Rendering::TriangleFace(0u, 2u, 3u)
		};

		triangles_->setFaces(triangleFaces);
		triangles_->setVertexSet(vertexSet_);
	}

	Rendering::GLESceneGraph::GLESTextureFramebuffer& glesTextureFramebuffer = textureFramebuffer_.force<Rendering::GLESceneGraph::GLESTextureFramebuffer>();
	Rendering::GLESceneGraph::GLESShaderProgram& glesShaderProgram = shaderProgram_.force<Rendering::GLESceneGraph::GLESShaderProgram>();
	Rendering::GLESceneGraph::GLESVertexSet& glesVertexSet = vertexSet_.force<Rendering::GLESceneGraph::GLESVertexSet>();
	Rendering::GLESceneGraph::GLESTriangles& glesTriangles = triangles_.force<Rendering::GLESceneGraph::GLESTriangles>();

	if (!glesTextureFramebuffer.bindFramebuffer())
	{
		return false;
	}

	glViewport(0, 0, targetWidth, targetHeight);
	glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

	glesShaderProgram.bind(SquareMatrix4(false), HomogenousMatrix4(false), HomogenousMatrix4(false), SquareMatrix3(false));
	glesVertexSet.bindVertexSet(glesShaderProgram.id());

	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D_ARRAY, depthTexture);

	glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

	const GLint locationTexture = glGetUniformLocation(glesShaderProgram.id(), "primaryTexture");
	Rendering::GLESceneGraph::GLESObject::setUniform(locationTexture, 0);

	const GLint locationTextureIndex = glGetUniformLocation(glesShaderProgram.id(), "primaryTextureIndex");
	Rendering::GLESceneGraph::GLESObject::setUniform(locationTextureIndex, 0); // left eye

	glesTriangles.drawTriangles();

	Frame frame;
	const bool result = textureFramebuffer_->copyColorTextureToFrame(frame);

	glesTextureFramebuffer.unbindFramebuffer();

	if (!result)
	{
		return false;
	}

	depthFrame_ = std::move(frame);

	return depthFrame_.isValid();
}

template <typename T>
bool DepthGrid::initializeFunctionPointer(const XrInstance xrInstance, const char* functionName, T& function)
{
	function = nullptr;

	const XrResult xrResult = xrGetInstanceProcAddr(xrInstance, functionName, (PFN_xrVoidFunction*)(&function));

	if (xrResult != XR_SUCCESS || function == nullptr)
	{
		Log::error() << "DepthGrid: Failed to access '" << functionName << "' function";
		return false;
	}

	return true;
}
