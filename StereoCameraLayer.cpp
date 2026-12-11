/*
 * Shows a side-by-side stereo camera image as two OpenXR quad layers, one for each eye (custom addition).
 */

#include "application/ocean/demo/media/externalcamera/quest/StereoCameraLayer.h"

#include <algorithm>
#include <cstring>

using namespace Ocean;

bool StereoCameraLayer::update(const XrSession xrSession, const Frame* frame)
{
	if (frame == nullptr || !frame->isValid() || xrSession == XR_NULL_HANDLE)
	{
		return false;
	}

	if (xrSwapchain_ != XR_NULL_HANDLE && hasImage_ && frame->timestamp() == lastFrameTimestamp_)
	{
		return true; // nothing new, the compositor keeps using the last image
	}

	const unsigned int width = frame->width();
	const unsigned int height = frame->height();

	if (width < 32u || height < 16u || (width % 2u) != 0u)
	{
		return false;
	}

	if (xrSwapchain_ == XR_NULL_HANDLE || width != swapchainWidth_ || height != swapchainHeight_)
	{
		release();

		if (!createSwapchain(xrSession, width, height))
		{
			return false;
		}
	}

	rgbaBuffer_.resize(size_t(width) * size_t(height) * 4u);

	if (!convertToRGBA(*frame, rgbaBuffer_.data()))
	{
		if (!reportedUnsupportedFormat_)
		{
			reportedUnsupportedFormat_ = true;
			Log::error() << "StereoCameraLayer: Unsupported camera pixel format " << FrameType::translatePixelFormat(frame->pixelFormat());
		}

		return false;
	}

	const XrSwapchainImageAcquireInfo acquireInfo = {XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
	uint32_t imageIndex = 0u;

	if (xrAcquireSwapchainImage(xrSwapchain_, &acquireInfo, &imageIndex) != XR_SUCCESS || imageIndex >= swapchainImages_.size())
	{
		return false;
	}

	XrSwapchainImageWaitInfo waitInfo = {XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
	waitInfo.timeout = XR_INFINITE_DURATION;

	const XrResult waitResult = xrWaitSwapchainImage(xrSwapchain_, &waitInfo);

	if (waitResult == XR_SUCCESS || waitResult == XR_SESSION_LOSS_PENDING)
	{
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, swapchainImages_[imageIndex].image);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, GLsizei(width), GLsizei(height), GL_RGBA, GL_UNSIGNED_BYTE, rgbaBuffer_.data());
		glBindTexture(GL_TEXTURE_2D, 0);
	}

	const XrSwapchainImageReleaseInfo releaseInfo = {XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
	xrReleaseSwapchainImage(xrSwapchain_, &releaseInfo);

	lastFrameTimestamp_ = frame->timestamp();
	hasImage_ = true;

	return true;
}

bool StereoCameraLayer::fillQuad(XrCompositionLayerQuad& quad, const bool displayLeftEye, const bool swapEyes, const XrSpace space, const XrPosef& pose, const float height) const
{
	if (!isValid())
	{
		return false;
	}

	// the left eye shows the left half of the camera image, unless the eyes are swapped
	const bool useLeftHalf = displayLeftEye != swapEyes;

	const int halfWidth = int(swapchainWidth_ / 2u);

	// the outermost pixels of every half are cut off (the camera shows a thin green line at some borders)
	const int inset = std::max(2, int(swapchainWidth_ / 320u));

	const int rectWidth = halfWidth - 2 * inset;
	const int rectHeight = int(swapchainHeight_) - 2 * inset;

	if (rectWidth <= 0 || rectHeight <= 0)
	{
		return false;
	}

	std::memset(&quad, 0, sizeof(XrCompositionLayerQuad));

	quad.type = XR_TYPE_COMPOSITION_LAYER_QUAD;
	quad.layerFlags = 0;
	quad.space = space;
	quad.eyeVisibility = displayLeftEye ? XR_EYE_VISIBILITY_LEFT : XR_EYE_VISIBILITY_RIGHT;

	quad.subImage.swapchain = xrSwapchain_;
	quad.subImage.imageRect.offset.x = (useLeftHalf ? 0 : halfWidth) + inset;
	quad.subImage.imageRect.offset.y = inset;
	quad.subImage.imageRect.extent.width = rectWidth;
	quad.subImage.imageRect.extent.height = rectHeight;
	quad.subImage.imageArrayIndex = 0u;

	quad.pose = pose;

	quad.size.height = height;
	quad.size.width = height * float(rectWidth) / float(rectHeight);

	return true;
}

void StereoCameraLayer::release()
{
	if (xrSwapchain_ != XR_NULL_HANDLE)
	{
		xrDestroySwapchain(xrSwapchain_);
		xrSwapchain_ = XR_NULL_HANDLE;
	}

	swapchainImages_.clear();

	swapchainWidth_ = 0u;
	swapchainHeight_ = 0u;

	hasImage_ = false;
	lastFrameTimestamp_ = Timestamp(false);
}

bool StereoCameraLayer::createSwapchain(const XrSession xrSession, const unsigned int width, const unsigned int height)
{
	constexpr int64_t glRGBA8 = 0x8058; // GL_RGBA8
	constexpr int64_t glSRGB8Alpha8 = 0x8C43; // GL_SRGB8_ALPHA8

	uint32_t formatCount = 0u;

	if (xrEnumerateSwapchainFormats(xrSession, 0u, &formatCount, nullptr) != XR_SUCCESS || formatCount == 0u)
	{
		Log::error() << "StereoCameraLayer: Failed to enumerate swapchain formats";
		return false;
	}

	std::vector<int64_t> formats(formatCount);

	if (xrEnumerateSwapchainFormats(xrSession, formatCount, &formatCount, formats.data()) != XR_SUCCESS)
	{
		return false;
	}

	// the camera bytes are already gamma encoded, so we use the sRGB format when available (its bytes are stored as they are)

	int64_t format = 0;

	if (std::find(formats.begin(), formats.end(), glSRGB8Alpha8) != formats.end())
	{
		format = glSRGB8Alpha8;
	}
	else if (std::find(formats.begin(), formats.end(), glRGBA8) != formats.end())
	{
		format = glRGBA8;
	}
	else
	{
		Log::error() << "StereoCameraLayer: No suitable swapchain format";
		return false;
	}

	XrSwapchainCreateInfo createInfo = {XR_TYPE_SWAPCHAIN_CREATE_INFO};
	createInfo.usageFlags = XR_SWAPCHAIN_USAGE_SAMPLED_BIT | XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
	createInfo.format = format;
	createInfo.sampleCount = 1u;
	createInfo.width = width;
	createInfo.height = height;
	createInfo.faceCount = 1u;
	createInfo.arraySize = 1u;
	createInfo.mipCount = 1u;

	if (xrCreateSwapchain(xrSession, &createInfo, &xrSwapchain_) != XR_SUCCESS)
	{
		Log::error() << "StereoCameraLayer: Failed to create the swapchain " << width << "x" << height;
		xrSwapchain_ = XR_NULL_HANDLE;
		return false;
	}

	uint32_t imageCount = 0u;

	if (xrEnumerateSwapchainImages(xrSwapchain_, 0u, &imageCount, nullptr) != XR_SUCCESS || imageCount == 0u)
	{
		release();
		return false;
	}

	swapchainImages_.assign(imageCount, {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR});

	if (xrEnumerateSwapchainImages(xrSwapchain_, imageCount, &imageCount, (XrSwapchainImageBaseHeader*)(swapchainImages_.data())) != XR_SUCCESS)
	{
		release();
		return false;
	}

	swapchainWidth_ = width;
	swapchainHeight_ = height;

	Log::info() << "StereoCameraLayer: Created swapchain " << width << "x" << height;

	return true;
}

// BEGIN-CONVERT

bool StereoCameraLayer::convertToRGBA(const Frame& frame, uint8_t* rgba)
{
	const unsigned int width = frame.width();
	const unsigned int height = frame.height();

	// OpenGL expects the first row at the bottom, camera images usually start at the top
	const bool flipRows = frame.pixelOrigin() != FrameType::ORIGIN_LOWER_LEFT;

	const FrameType::PixelFormat pixelFormat = frame.pixelFormat();

	for (unsigned int y = 0u; y < height; ++y)
	{
		const uint8_t* source = frame.constrow<uint8_t>(y);

		const unsigned int targetRow = flipRows ? (height - 1u - y) : y;
		uint8_t* target = rgba + size_t(targetRow) * size_t(width) * 4u;

		switch (pixelFormat)
		{
			case FrameType::FORMAT_Y8:
			{
				for (unsigned int x = 0u; x < width; ++x)
				{
					target[4u * x + 0u] = source[x];
					target[4u * x + 1u] = source[x];
					target[4u * x + 2u] = source[x];
					target[4u * x + 3u] = 255u;
				}

				break;
			}

			case FrameType::FORMAT_YUYV16:
			{
				// only the luminance is used (grayscale), this is what the IR night vision needs

				for (unsigned int x = 0u; x < width; ++x)
				{
					const uint8_t luminance = source[2u * x];

					target[4u * x + 0u] = luminance;
					target[4u * x + 1u] = luminance;
					target[4u * x + 2u] = luminance;
					target[4u * x + 3u] = 255u;
				}

				break;
			}

			case FrameType::FORMAT_RGB24:
			{
				for (unsigned int x = 0u; x < width; ++x)
				{
					target[4u * x + 0u] = source[3u * x + 0u];
					target[4u * x + 1u] = source[3u * x + 1u];
					target[4u * x + 2u] = source[3u * x + 2u];
					target[4u * x + 3u] = 255u;
				}

				break;
			}

			case FrameType::FORMAT_BGR24:
			{
				for (unsigned int x = 0u; x < width; ++x)
				{
					target[4u * x + 0u] = source[3u * x + 2u];
					target[4u * x + 1u] = source[3u * x + 1u];
					target[4u * x + 2u] = source[3u * x + 0u];
					target[4u * x + 3u] = 255u;
				}

				break;
			}

			case FrameType::FORMAT_RGBA32:
			{
				for (unsigned int x = 0u; x < width; ++x)
				{
					target[4u * x + 0u] = source[4u * x + 0u];
					target[4u * x + 1u] = source[4u * x + 1u];
					target[4u * x + 2u] = source[4u * x + 2u];
					target[4u * x + 3u] = 255u;
				}

				break;
			}

			case FrameType::FORMAT_BGRA32:
			{
				for (unsigned int x = 0u; x < width; ++x)
				{
					target[4u * x + 0u] = source[4u * x + 2u];
					target[4u * x + 1u] = source[4u * x + 1u];
					target[4u * x + 2u] = source[4u * x + 0u];
					target[4u * x + 3u] = 255u;
				}

				break;
			}

			default:
				return false;
		}
	}

	return true;
}

// END-CONVERT
