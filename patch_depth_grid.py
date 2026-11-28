"""
Patches the ExternalCamera demo so that it shows a depth-colored grid over the passthrough view.
Run from the repository root, AFTER the passthrough patch step. DepthGrid.h/.cpp must already be in the quest folder.
"""
import os
import sys

base = "impl/application/ocean/demo/media/externalcamera/quest/"


def patch(path, edits):
    s = open(path).read()
    for name, anchor, replacement in edits:
        if s.count(anchor) != 1:
            print("anchor not found (or not unique): " + name + " in " + path)
            sys.exit(1)
        s = s.replace(anchor, replacement, 1)
    open(path, "w").write(s)


for needed in ("DepthGrid.h", "DepthGrid.cpp"):
    if not os.path.exists(base + needed):
        print("anchor not found: missing " + base + needed)
        sys.exit(1)

# ---------------------------------------------------------------- header

patch(base + "ExternalCameraApplication.h", [
    (
        "header include",
        '#include "ocean/rendering/Transform.h"\n',
        '#include "ocean/rendering/Transform.h"\n'
        '#include "ocean/rendering/FrameTexture2D.h"\n'
        '\n'
        '#include "application/ocean/demo/media/externalcamera/quest/DepthGrid.h"\n',
    ),
    (
        "header declarations",
        "\t\tvoid onButtonReleased(const Ocean::Platform::Meta::Quest::OpenXR::TrackedController::ButtonType buttons, const Ocean::Timestamp& timestamp) override;\n",
        "\t\tvoid onButtonReleased(const Ocean::Platform::Meta::Quest::OpenXR::TrackedController::ButtonType buttons, const Ocean::Timestamp& timestamp) override;\n"
        "\n"
        "\t\t/**\n"
        "\t\t * Returns the OpenXR extensions necessary for this application (adds the environment depth extension).\n"
        "\t\t */\n"
        "\t\tStringSet necessaryOpenXRExtensionNames() const override;\n"
        "\n"
        "\t\t/**\n"
        "\t\t * Event function called when the OpenXR session is stopping (releases the depth provider).\n"
        "\t\t */\n"
        "\t\tvoid onOpenXRSessionStopping() override;\n"
        "\n"
        "\t\t/**\n"
        "\t\t * Updates the depth grid overlay, called every frame.\n"
        "\t\t */\n"
        "\t\tvoid updateDepthGrid(const XrTime& xrPredictedDisplayTime, const Ocean::Timestamp& predictedDisplayTime);\n",
    ),
    (
        "header members",
        "\t\tOcean::Timestamp disabledCustomExposureDurationTimestamp_;\n",
        "\t\tOcean::Timestamp disabledCustomExposureDurationTimestamp_;\n"
        "\n"
        "\t\t/// The depth provider and grid generator.\n"
        "\t\tDepthGrid depthGrid_;\n"
        "\n"
        "\t\t/// True, once the scene (depth) permission has been granted.\n"
        "\t\tbool depthPermissionGranted_ = false;\n"
        "\n"
        "\t\t/// True, once the depth provider has been initialized (or tried to).\n"
        "\t\tbool depthInitializeAttempted_ = false;\n"
        "\n"
        "\t\t/// The head-locked panel showing the depth grid.\n"
        "\t\tOcean::Rendering::TransformRef renderingTransformGrid_;\n"
        "\n"
        "\t\t/// The texture of the depth grid panel.\n"
        "\t\tOcean::Rendering::FrameTexture2DRef renderingTextureGrid_;\n"
        "\n"
        "\t\t/// The text showing depth information.\n"
        "\t\tOcean::Rendering::TextRef renderingTextDepth_;\n"
        "\n"
        "\t\t/// The aspect ratio of the USB camera window.\n"
        "\t\tOcean::Scalar cameraAspectRatio_ = Ocean::Scalar(16) / Ocean::Scalar(9);\n",
    ),
])

# ---------------------------------------------------------------- source

panel_block = """	scene->addChild(renderingTransform_);

	// the head-locked depth grid panel (see-through, updated every frame)
	{
		const Scalar panelWidth = Scalar(2.0f * DepthGrid::tanHalfFovX_ * DepthGrid::panelDistance_);
		const Scalar panelHeight = Scalar(2.0f * DepthGrid::tanHalfFovY_ * DepthGrid::panelDistance_);

		Frame initialGridFrame(FrameType(32u, 24u, FrameType::FORMAT_RGBA32, FrameType::ORIGIN_UPPER_LEFT));

		for (unsigned int y = 0u; y < initialGridFrame.height(); ++y)
		{
			std::memset(initialGridFrame.row<uint8_t>(y), 0, initialGridFrame.width() * 4u);
		}

		Rendering::AttributeSetRef gridAttributeSet;
		renderingTransformGrid_ = Rendering::Utilities::createPanel(engine_, panelWidth, std::move(initialGridFrame), panelHeight, false /*bothSides*/, &renderingTextureGrid_, false /*createMipmaps*/, &gridAttributeSet);

		if (renderingTransformGrid_ && gridAttributeSet)
		{
			// transparent pixels of the grid texture must let the passthrough image shine through

			const Rendering::BlendAttributeRef blendAttribute = engine_->factory().createBlendAttribute();
			blendAttribute->setSourceFunction(Rendering::BlendAttribute::FUNCTION_SOURCE_ALPHA);
			blendAttribute->setDestinationFunction(Rendering::BlendAttribute::FUNCTION_ONE_MINUS_SOURCE_ALPHA);

			gridAttributeSet->addAttribute(blendAttribute);

			Rendering::TransformRef gridTextTransform = Rendering::Utilities::createText(*engine_, "", RGBAColor(1.0f, 1.0f, 1.0f), RGBAColor(0.0f, 0.0f, 0.0f), false /*shaded*/, 0, 0, Scalar(0.04) /*fixedLineHeight*/, Rendering::Text::AM_CENTER, Rendering::Text::HA_CENTER, Rendering::Text::VA_BOTTOM, "", "", &renderingTextDepth_);
			gridTextTransform->setTransformation(HomogenousMatrix4(Vector3(0, Scalar(-0.6), Scalar(0.01))));
			renderingTransformGrid_->addChild(std::move(gridTextTransform));

			scene->addChild(renderingTransformGrid_);
		}
	}
"""

glue = """
	updateDepthGrid(xrPredictedDisplayTime, predictedDisplayTime);
}

void ExternalCameraApplication::onButtonPressed("""

appended = """

ExternalCameraApplication::StringSet ExternalCameraApplication::necessaryOpenXRExtensionNames() const
{
	StringSet extensionNames = VRNativeApplicationAdvanced::necessaryOpenXRExtensionNames();

	extensionNames.emplace(XR_META_ENVIRONMENT_DEPTH_EXTENSION_NAME);

	return extensionNames;
}

void ExternalCameraApplication::onOpenXRSessionStopping()
{
	depthGrid_.release();
	depthInitializeAttempted_ = false;

	VRNativeApplicationAdvanced::onOpenXRSessionStopping();
}

void ExternalCameraApplication::updateDepthGrid(const XrTime& xrPredictedDisplayTime, const Timestamp& /*predictedDisplayTime*/)
{
	if (!depthPermissionGranted_ || !engine_ || !renderingTransformGrid_ || !renderingTextureGrid_)
	{
		return;
	}

	if (!depthInitializeAttempted_)
	{
		depthInitializeAttempted_ = true;

		if (!depthGrid_.initialize(XrInstance(xrInstance_), XrSession(xrSession_)))
		{
			Log::error() << "Failed to initialize the depth grid";
		}
	}

	if (!depthGrid_.isRunning())
	{
		return;
	}

	const HomogenousMatrix4 world_T_device = locateSpace(xrSpaceView_.object(), xrPredictedDisplayTime);

	if (!world_T_device.isValid())
	{
		return;
	}

	// the grid panel is locked with the headset

	renderingTransformGrid_->setTransformation(world_T_device * HomogenousMatrix4(Vector3(0, 0, -Scalar(DepthGrid::panelDistance_))));

	if (!depthGrid_.update(engine_, baseSpace(), xrPredictedDisplayTime))
	{
		return;
	}

	const bool windowVisible = renderingTransformCamera_ && renderingTransformCamera_->visible();

	HomogenousMatrix4 window_T_device(false);

	if (windowVisible)
	{
		// the same placement as used for the camera window in onPreRender()

		const HomogenousMatrix4 world_T_window = anchorCameraInWorld_ ? HomogenousMatrix4(Vector3(0, 0, -2)) : HomogenousMatrix4(world_T_device * HomogenousMatrix4(Vector3(0, 0, -2)));

		window_T_device = world_T_window.inverted() * world_T_device;
	}

	std::string info;
	Frame gridFrame = depthGrid_.createGridFrame(windowVisible, window_T_device, cameraAspectRatio_, info);

	if (gridFrame.isValid())
	{
		renderingTextureGrid_->setTexture(std::move(gridFrame));

		if (renderingTextDepth_)
		{
			renderingTextDepth_->setText(info);
		}
	}
}
"""

cpp = base + "ExternalCameraApplication.cpp"

patch(cpp, [
    (
        "cpp include",
        '#include "ocean/rendering/Utilities.h"\n',
        '#include "ocean/rendering/Utilities.h"\n'
        '#include "ocean/rendering/AttributeSet.h"\n'
        '#include "ocean/rendering/BlendAttribute.h"\n'
        '\n'
        '#include <cstring>\n',
    ),
    (
        "permission",
        "\tVRNativeApplicationAdvanced::onAndroidPermissionGranted(permission);\n",
        "\tVRNativeApplicationAdvanced::onAndroidPermissionGranted(permission);\n"
        "\n"
        '\tif (permission == "com.oculus.permission.USE_SCENE")\n'
        "\t{\n"
        '\t\tLog::info() << "Scene (depth) permission granted";\n'
        "\n"
        "\t\tdepthPermissionGranted_ = true;\n"
        "\t}\n",
    ),
    (
        "permission request",
        '\t\tLog::info() << "Camera permission granted";\n',
        '\t\tLog::info() << "Camera permission granted";\n'
        "\n"
        "\t\t// the depth sensor needs the scene permission, we ask for it after the camera permission\n"
        '\t\trequestAndroidPermission("com.oculus.permission.USE_SCENE");\n',
    ),
    ("grid panel", "\tscene->addChild(renderingTransform_);\n", panel_block),
    (
        "release",
        "\trenderingTextProperties_.release();\n",
        "\trenderingTextProperties_.release();\n"
        "\n"
        "\trenderingTransformGrid_.release();\n"
        "\trenderingTextureGrid_.release();\n"
        "\trenderingTextDepth_.release();\n",
    ),
    (
        "aspect ratio",
        "const Scalar aspectRatio = Scalar(frame->width()) / Scalar(frame->height());\n",
        "const Scalar aspectRatio = Scalar(frame->width()) / Scalar(frame->height());\n"
        "\t\t\t\tcameraAspectRatio_ = aspectRatio;\n",
    ),
    ("onPreRender end", "}\n\nvoid ExternalCameraApplication::onButtonPressed(", glue),
])

s = open(cpp).read()
s = s.rstrip("\n") + "\n" + appended
open(cpp, "w").write(s)

print("depth grid patch applied")
