/*
 * Shows a side-by-side stereo camera image as two OpenXR quad layers, one for each eye (custom addition).
 * The left half of the camera image is only visible to the left eye, the right half only to the right eye.
 */

#ifndef OCEAN_META_APPLICATION_DEMO_MEDIA_EXTERNALCAMERA_QUEST_STEREO_CAMERA_LAYER_H
#define OCEAN_META_APPLICATION_DEMO_MEDIA_EXTERNALCAMERA_QUEST_STEREO_CAMERA_LAYER_H

#include "application/ocean/demo/platform/meta/quest/openxr/ApplicationDemoPlatformMetaQuestOpenXR.h"

#include "ocean/platform/meta/quest/openxr/application/VRNativeApplicationAdvanced.h"

#include <vector>

/**
 * This class converts the frames of a side-by-side stereo camera into a swapchain image and describes the two per-eye quad layers.
 */
class StereoCameraLayer
{
	public:

		/**
		 * Uploads a new camera frame into the swapchain image (creates the swapchain when necessary).
		 * Must be called from the rendering thread, while the OpenGL ES context is current.
		 * @param xrSession The OpenXR session, must be valid
		 * @param frame The new camera frame (both halves side by side), must be valid
		 * @return True, if the frame is available in the swapchain
		 */
		bool update(const XrSession xrSession, const Ocean::Frame* frame);

		/**
		 * Fills the description of a quad layer which shows one half of the camera image to one eye.
		 * @param quad The quad layer to fill
		 * @param displayLeftEye True, if the layer is for the left eye of the headset
		 * @param swapEyes True, to swap the camera halves between the eyes
		 * @param space The space in which the pose is defined
		 * @param pose The pose of the quad
		 * @param height The height of the quad in meters
		 * @return True, if the layer is valid
		 */
		bool fillQuad(XrCompositionLayerQuad& quad, const bool displayLeftEye, const bool swapEyes, const XrSpace space, const XrPosef& pose, const float height) const;

		/**
		 * Releases the swapchain.
		 */
		void release();

		/**
		 * Returns whether a camera image is available.
		 */
		inline bool isValid() const;

	protected:

		/**
		 * Creates the swapchain.
		 */
		bool createSwapchain(const XrSession xrSession, const unsigned int width, const unsigned int height);

		/**
		 * Converts a camera frame into RGBA, rows are stored bottom-up as expected for OpenGL.
		 */
		static bool convertToRGBA(const Ocean::Frame& frame, uint8_t* rgba);

	protected:

		/// The OpenXR swapchain.
		XrSwapchain xrSwapchain_ = XR_NULL_HANDLE;

		/// The OpenGL ES images of the swapchain.
		std::vector<XrSwapchainImageOpenGLESKHR> swapchainImages_;

		/// The size of the swapchain.
		unsigned int swapchainWidth_ = 0u;
		unsigned int swapchainHeight_ = 0u;

		/// The timestamp of the last uploaded frame.
		Ocean::Timestamp lastFrameTimestamp_;

		/// True, once a frame has been uploaded.
		bool hasImage_ = false;

		/// True, if the unsupported pixel format has been reported already.
		bool reportedUnsupportedFormat_ = false;

		/// The converted pixels.
		std::vector<uint8_t> rgbaBuffer_;
};

inline bool StereoCameraLayer::isValid() const
{
	return xrSwapchain_ != XR_NULL_HANDLE && hasImage_;
}

#endif // OCEAN_META_APPLICATION_DEMO_MEDIA_EXTERNALCAMERA_QUEST_STEREO_CAMERA_LAYER_H
