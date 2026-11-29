/*
 * Depth grid helper for the ExternalCamera demo (custom addition).
 */

#include "application/ocean/demo/media/externalcamera/quest/DepthDots.h"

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

	const XrPosef& pose = depthImage.views[0].pose;

	world_T_depthCamera_ = HomogenousMatrix4(Vector3(Scalar(pose.position.x), Scalar(pose.position.y), Scalar(pose.position.z)), Quaternion(Scalar(pose.orientation.w), Scalar(pose.orientation.x), Scalar(pose.orientation.y), Scalar(pose.orientation.z)));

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
	// the depth image uses the convention of regular OpenGL depth textures: 0 = near plane, 1 = far plane
	// (XR_META_environment_depth: "same format and convention as regular OpenGL depth textures")

	if (!(rawDepth >= 0.0f && rawDepth < 0.9999f))
	{
		return -1.0f;
	}

	float meters = 0.0f;

	if (std::isfinite(farZ_) && farZ_ > nearZ_)
	{
		const float ndc = rawDepth * 2.0f - 1.0f;

		meters = (2.0f * nearZ_ * farZ_) / (farZ_ + nearZ_ - ndc * (farZ_ - nearZ_));
	}
	else
	{
		// farZ < nearZ (or infinity) means an infinite projection matrix is used

		meters = nearZ_ / (1.0f - rawDepth);
	}

	if (!(meters >= nearZ_ * 0.5f && meters <= 6.0f))
	{
		return -1.0f;
	}

	return meters;
}

float DepthGrid::distanceForRay(const float tanX, const float tanY) const
{
	constexpr int spread = 3;

	float values[9];
	size_t count = 0;

	for (int dy = -1; dy <= 1; ++dy)
	{
		for (int dx = -1; dx <= 1; ++dx)
		{
			const float raw = rawDepthAt(tanX, tanY, dx * spread, dy * spread);

			if (raw >= 0.0f)
			{
				const float meters = rawDepthToMeters(raw);

				if (meters >= 0.0f)
				{
					values[count++] = meters;
				}
			}
		}
	}

	if (count < 5)
	{
		// too few reliable samples
		return -1.0f;
	}

	std::sort(values, values + count);

	return values[count / 2]; // median
}

static inline float component(const Vector3& v, const unsigned int axis)
{
	return axis == 0u ? float(v.x()) : (axis == 1u ? float(v.y()) : float(v.z()));
}

bool DepthGrid::createDotVertices(Vectors3& vertices, const float spacing) const
{
	if (!depthFrame_.isValid() || !world_T_depthCamera_.isValid() || spacing <= 0.0f)
	{
		return false;
	}

	constexpr unsigned int columns = gridColumns_;
	constexpr unsigned int rows = gridRows_;

	// the lattice of surface points in world coordinates, (columns + 1) x (rows + 1)

	std::vector<Vector3> lattice((columns + 1u) * (rows + 1u));
	std::vector<float> latticeDistance((columns + 1u) * (rows + 1u), -1.0f);

	for (unsigned int row = 0u; row <= rows; ++row)
	{
		for (unsigned int column = 0u; column <= columns; ++column)
		{
			const float u = float(column) / float(columns) * 0.996f + 0.002f;
			const float vUp = (1.0f - float(row) / float(rows)) * 0.996f + 0.002f;

			const float tanX = tanLeft_ + u * (tanRight_ - tanLeft_);
			const float tanY = tanDown_ + vUp * (tanUp_ - tanDown_);

			const float distance = distanceForRay(tanX, tanY);

			if (distance >= 0.0f && distance <= 4.5f)
			{
				lattice[row * (columns + 1u) + column] = world_T_depthCamera_ * Vector3(Scalar(tanX * distance), Scalar(tanY * distance), Scalar(-distance));
				latticeDistance[row * (columns + 1u) + column] = distance;
			}
		}
	}

	const Vector3 cameraPosition = world_T_depthCamera_ * Vector3(0, 0, 0);

	// unused dots are parked one meter behind the depth camera, outside of the view

	const Vector3 parkingPoint = world_T_depthCamera_ * Vector3(0, 0, 1);

	vertices.assign(size_t(dotSlotCount_), parkingPoint);

	size_t dotCount = 0;

	for (unsigned int row = 0u; row < rows; ++row)
	{
		for (unsigned int column = 0u; column < columns; ++column)
		{
			const unsigned int topLeft = row * (columns + 1u) + column;
			const unsigned int topRight = topLeft + 1u;
			const unsigned int bottomLeft = topLeft + (columns + 1u);
			const unsigned int bottomRight = bottomLeft + 1u;

			const unsigned int triangles[2][3] = {{topLeft, bottomLeft, bottomRight}, {topLeft, bottomRight, topRight}};

			for (const unsigned int* triangle : triangles)
			{
				const float d0 = latticeDistance[triangle[0]];
				const float d1 = latticeDistance[triangle[1]];
				const float d2 = latticeDistance[triangle[2]];

				if (d0 < 0.0f || d1 < 0.0f || d2 < 0.0f)
				{
					continue;
				}

				const float nearestDistance = std::min(d0, std::min(d1, d2));
				const float farthestDistance = std::max(d0, std::max(d1, d2));

				// a large jump in depth inside one triangle means it spans an object edge

				if (farthestDistance - nearestDistance > 0.12f + 0.12f * nearestDistance)
				{
					continue;
				}

				const Vector3 p[3] = {lattice[triangle[0]], lattice[triangle[1]], lattice[triangle[2]]};

				const Vector3 e1 = p[1] - p[0];
				const Vector3 e2 = p[2] - p[0];

				const float normal[3] = {float(e1.y() * e2.z() - e1.z() * e2.y()), float(e1.z() * e2.x() - e1.x() * e2.z()), float(e1.x() * e2.y() - e1.y() * e2.x())};

				const float normalLength = std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);

				if (normalLength < 1e-9f)
				{
					continue;
				}

				// surfaces seen at a very shallow angle are not reliable

				const Vector3 centroid = (p[0] + p[1] + p[2]) * Scalar(1.0f / 3.0f);
				const Vector3 toCentroid = centroid - cameraPosition;

				const float viewLength = std::sqrt(float(toCentroid.x() * toCentroid.x() + toCentroid.y() * toCentroid.y() + toCentroid.z() * toCentroid.z()));

				if (viewLength < 1e-6f)
				{
					continue;
				}

				const float cosine = std::fabs(normal[0] * float(toCentroid.x()) + normal[1] * float(toCentroid.y()) + normal[2] * float(toCentroid.z())) / (normalLength * viewLength);

				if (cosine < 0.25f)
				{
					continue;
				}

				// the dominant axis of the normal (the surface is mostly perpendicular to it), the dots lie on the grid of the two other axes

				unsigned int axisC = 0u;

				if (std::fabs(normal[1]) > std::fabs(normal[axisC]))
				{
					axisC = 1u;
				}

				if (std::fabs(normal[2]) > std::fabs(normal[axisC]))
				{
					axisC = 2u;
				}

				const unsigned int axisA = (axisC + 1u) % 3u;
				const unsigned int axisB = (axisC + 2u) % 3u;

				const float u[3] = {component(p[0], axisA) / spacing, component(p[1], axisA) / spacing, component(p[2], axisA) / spacing};
				const float v[3] = {component(p[0], axisB) / spacing, component(p[1], axisB) / spacing, component(p[2], axisB) / spacing};
				const float c[3] = {component(p[0], axisC), component(p[1], axisC), component(p[2], axisC)};

				const float determinant = (v[1] - v[2]) * (u[0] - u[2]) + (u[2] - u[1]) * (v[0] - v[2]);

				if (std::fabs(determinant) < 1e-9f)
				{
					continue;
				}

				const float firstU = std::ceil(std::min(u[0], std::min(u[1], u[2])));
				const float lastU = std::floor(std::max(u[0], std::max(u[1], u[2])));
				const float firstV = std::ceil(std::min(v[0], std::min(v[1], v[2])));
				const float lastV = std::floor(std::max(v[0], std::max(v[1], v[2])));

				unsigned int dotsOfTriangle = 0u;

				for (float iu = firstU; iu <= lastU && dotsOfTriangle < 2u; iu += 1.0f)
				{
					for (float iv = firstV; iv <= lastV && dotsOfTriangle < 2u; iv += 1.0f)
					{
						const float w0 = ((v[1] - v[2]) * (iu - u[2]) + (u[2] - u[1]) * (iv - v[2])) / determinant;
						const float w1 = ((v[2] - v[0]) * (iu - u[2]) + (u[0] - u[2]) * (iv - v[2])) / determinant;
						const float w2 = 1.0f - w0 - w1;

						if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f)
						{
							continue;
						}

						if (dotCount >= size_t(dotSlotCount_))
						{
							return true;
						}

						float position[3];
						position[axisA] = iu * spacing;
						position[axisB] = iv * spacing;
						position[axisC] = w0 * c[0] + w1 * c[1] + w2 * c[2];

						vertices[dotCount++] = Vector3(Scalar(position[0]), Scalar(position[1]), Scalar(position[2]));
						++dotsOfTriangle;
					}
				}
			}
		}
	}

	return true;
}

// END-GRID-LOGIC

std::string DepthGrid::debugInfo() const
{
	char buffer[320];

	const Vector3 position = world_T_depthCamera_.isValid() ? world_T_depthCamera_ * Vector3(0, 0, 0) : Vector3(0, 0, 0);

	const float centerRaw = rawDepthAt(0.0f, 0.0f);
	const float centerMeters = centerRaw >= 0.0f ? rawDepthToMeters(centerRaw) : -1.0f;

	std::snprintf(buffer, sizeof(buffer), "DepthGrid: nearZ %.3f farZ %.3f, depth image %ux%u, fov tan L %.2f R %.2f U %.2f D %.2f, center raw %.4f -> %.2f m, camera at %.2f %.2f %.2f", nearZ_, farZ_, depthFrame_.width(), depthFrame_.height(), tanLeft_, tanRight_, tanUp_, tanDown_, centerRaw, centerMeters, float(position.x()), float(position.y()), float(position.z()));

	return std::string(buffer);
}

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
