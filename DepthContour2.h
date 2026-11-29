/*
 * Depth grid helper for the ExternalCamera demo (custom addition).
 * Reads the Quest environment depth (XR_META_environment_depth) and turns it into a see-through grid texture.
 */

#ifndef OCEAN_META_APPLICATION_DEMO_MEDIA_EXTERNALCAMERA_QUEST_DEPTH_CONTOUR2_H
#define OCEAN_META_APPLICATION_DEMO_MEDIA_EXTERNALCAMERA_QUEST_DEPTH_CONTOUR2_H

#include "application/ocean/demo/platform/meta/quest/openxr/ApplicationDemoPlatformMetaQuestOpenXR.h"

#include "ocean/platform/meta/quest/openxr/application/VRNativeApplicationAdvanced.h"

#include "ocean/rendering/Group.h"

#include <string>
#include <vector>

/**
 * This class reads the continuous environment depth of a Quest 3 and creates a grid image from it.
 */
class DepthGrid
{
	public:

		/// The number of grid cells in horizontal direction.
		static constexpr unsigned int gridColumns_ = 48u;

		/// The number of grid cells in vertical direction.
		static constexpr unsigned int gridRows_ = 36u;

		/// The number of line segment slots: two triangles per cell, up to one segment per world axis.
		static constexpr unsigned int contourSlotCount_ = gridColumns_ * gridRows_ * 2u * 3u;

	public:

		/**
		 * Creates the depth provider and starts it.
		 * @param xrInstance The OpenXR instance, must be valid
		 * @param xrSession The OpenXR session, must be valid
		 * @return True, if succeeded
		 */
		bool initialize(const XrInstance xrInstance, const XrSession xrSession);

		/**
		 * Stops and releases the depth provider.
		 */
		void release();

		/**
		 * Returns whether the depth provider is running.
		 */
		inline bool isRunning() const;

		/**
		 * Acquires the newest depth image and stores it as 32 bit float frame.
		 * @param engine The rendering engine, must be valid
		 * @param xrBaseSpace The base space
		 * @param xrTime The predicted display time
		 * @return True, if a new depth frame is available
		 */
		bool update(const Ocean::Rendering::EngineRef& engine, const XrSpace xrBaseSpace, const XrTime xrTime);

		/**
		 * Creates line segments that form a grid fixed in the world and laid on the real surfaces.
		 * The grid lines are the places where the surfaces seen by the depth sensor cross the planes x, y and z = n * spacing.
		 * Every segment slot has three vertices (a, b, b), unused slots are collapsed into a hidden point.
		 * @param vertices The resulting vertices, contourSlotCount_ * 3 of them
		 * @param spacing The distance between two grid lines, in meters
		 * @return True, if depth is available
		 */
		bool createContourVertices(Ocean::Vectors3& vertices, const float spacing) const;

		/**
		 * Returns a short text with the current depth parameters and the distance in the middle of the view (for the log).
		 */
		std::string debugInfo() const;

	protected:

		/**
		 * Renders the depth texture array (left eye) into a float frame.
		 */
		bool extract(const Ocean::Rendering::EngineRef& engine, const GLuint depthTexture, const uint32_t width, const uint32_t height);

		/**
		 * Converts a raw depth buffer value to meters, negative if invalid.
		 */
		float rawDepthToMeters(const float rawDepth) const;

		/**
		 * Returns the raw depth buffer value for a viewing direction (given as tangents), negative if outside the depth image.
		 * @param tanX The horizontal tangent of the viewing direction
		 * @param tanY The vertical tangent of the viewing direction
		 * @param offsetX Optional pixel offset in x direction
		 * @param offsetY Optional pixel offset in y direction
		 */
		float rawDepthAt(const float tanX, const float tanY, const int offsetX = 0, const int offsetY = 0) const;

		/**
		 * Returns the distance in meters for a viewing direction (given as tangents), negative if invalid.
		 */
		float distanceForRay(const float tanX, const float tanY) const;

		/**
		 * Loads an OpenXR extension function.
		 */
		template <typename T>
		static bool initializeFunctionPointer(const XrInstance xrInstance, const char* functionName, T& function);

	protected:

		/// True, if the depth provider is running.
		bool isRunning_ = false;

		/// The OpenXR environment depth provider.
		XrEnvironmentDepthProviderMETA xrEnvironmentDepthProvider_ = XR_NULL_HANDLE;

		/// The OpenXR environment depth swapchain.
		XrEnvironmentDepthSwapchainMETA xrEnvironmentDepthSwapchain_ = XR_NULL_HANDLE;

		/// The depth swapchain state (width/height).
		XrEnvironmentDepthSwapchainStateMETA xrEnvironmentDepthSwapchainState_ = {};

		/// The OpenGLES swapchain images.
		std::vector<XrSwapchainImageOpenGLESKHR> swapChainImages_;

		/// The extension functions.
		PFN_xrCreateEnvironmentDepthProviderMETA xrCreateEnvironmentDepthProviderMETA_ = nullptr;
		PFN_xrDestroyEnvironmentDepthProviderMETA xrDestroyEnvironmentDepthProviderMETA_ = nullptr;
		PFN_xrStartEnvironmentDepthProviderMETA xrStartEnvironmentDepthProviderMETA_ = nullptr;
		PFN_xrStopEnvironmentDepthProviderMETA xrStopEnvironmentDepthProviderMETA_ = nullptr;
		PFN_xrCreateEnvironmentDepthSwapchainMETA xrCreateEnvironmentDepthSwapchainMETA_ = nullptr;
		PFN_xrDestroyEnvironmentDepthSwapchainMETA xrDestroyEnvironmentDepthSwapchainMETA_ = nullptr;
		PFN_xrEnumerateEnvironmentDepthSwapchainImagesMETA xrEnumerateEnvironmentDepthSwapchainImagesMETA_ = nullptr;
		PFN_xrGetEnvironmentDepthSwapchainStateMETA xrGetEnvironmentDepthSwapchainStateMETA_ = nullptr;
		PFN_xrAcquireEnvironmentDepthImageMETA xrAcquireEnvironmentDepthImageMETA_ = nullptr;

		/// The OpenXR instance (needed for error messages).
		XrInstance xrInstance_ = XR_NULL_HANDLE;

		/// The newest depth frame (raw depth buffer values, 32 bit float).
		Ocean::Frame depthFrame_;

		/// The near plane of the depth image.
		float nearZ_ = 0.1f;

		/// The far plane of the depth image (may be infinity).
		float farZ_ = 0.0f;

		/// The pose of the depth camera, in the base space.
		Ocean::HomogenousMatrix4 world_T_depthCamera_ = Ocean::HomogenousMatrix4(false);

		/// The tangents of the depth image's field of view.
		float tanLeft_ = -1.0f;
		float tanRight_ = 1.0f;
		float tanUp_ = 1.0f;
		float tanDown_ = -1.0f;

		/// Helper objects to copy the depth texture into memory.
		Ocean::Rendering::TextureFramebufferRef textureFramebuffer_;
		Ocean::Rendering::ShaderProgramRef shaderProgram_;
		Ocean::Rendering::VertexSetRef vertexSet_;
		Ocean::Rendering::TrianglesRef triangles_;
};

inline bool DepthGrid::isRunning() const
{
	return isRunning_;
}

#endif // OCEAN_META_APPLICATION_DEMO_MEDIA_EXTERNALCAMERA_QUEST_DEPTH_CONTOUR2_H
