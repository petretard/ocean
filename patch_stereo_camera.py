"""
Adds a stereo mode for side-by-side cameras (such as the PS4 camera in its 1280x400 mode) to the ExternalCamera demo:
the left half of the camera image is shown to the left eye only, the right half to the right eye only.
Run from the repository root. StereoCameraLayer.h/.cpp must already be in the quest folder.
This patch does not depend on the depth dot patch, both can be applied in any order.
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
    return s


for needed in ("StereoCameraLayer.h", "StereoCameraLayer.cpp"):
    if not os.path.exists(base + needed):
        print("anchor not found: missing " + base + needed)
        sys.exit(1)

# ---------------------------------------------------------------- header

patch(base + "ExternalCameraApplication.h", [
    (
        "header include",
        '#include "ocean/rendering/Transform.h"\n',
        '#include "ocean/rendering/Transform.h"\n'
        '\n'
        '#include "application/ocean/demo/media/externalcamera/quest/StereoCameraLayer.h"\n',
    ),
    (
        "header declarations",
        "\t\tvoid onButtonReleased(const Ocean::Platform::Meta::Quest::OpenXR::TrackedController::ButtonType buttons, const Ocean::Timestamp& timestamp) override;\n",
        "\t\tvoid onButtonReleased(const Ocean::Platform::Meta::Quest::OpenXR::TrackedController::ButtonType buttons, const Ocean::Timestamp& timestamp) override;\n"
        "\n"
        "\t\t/**\n"
        "\t\t * Adds the per-eye camera layers of the stereo mode behind the rendered scene.\n"
        "\t\t */\n"
        "\t\tvoid onAddCompositorBackLayers(XrCompositorLayerUnions& xrCompositorLayerUnions) override;\n"
        "\n"
        "\t\t/**\n"
        "\t\t * Uploads the newest camera frame for the stereo mode, called every frame.\n"
        "\t\t */\n"
        "\t\tvoid updateStereoCamera();\n",
    ),
    (
        "header members",
        "\t\tOcean::Timestamp disabledCustomExposureDurationTimestamp_;\n",
        "\t\tOcean::Timestamp disabledCustomExposureDurationTimestamp_;\n"
        "\n"
        "\t\t/// The per-eye layers showing the halves of a side-by-side stereo camera.\n"
        "\t\tStereoCameraLayer stereoCameraLayer_;\n"
        "\n"
        "\t\t/// True, to show the left half of the camera image to the left eye and the right half to the right eye.\n"
        "\t\tbool stereoSplitEnabled_ = false;\n"
        "\n"
        "\t\t/// True, to swap the camera halves between the eyes.\n"
        "\t\tbool stereoSwapEyes_ = false;\n",
    ),
])

# ---------------------------------------------------------------- source

menu_entries = """menuGroupEntries.emplace_back("Stereo split (side-by-side camera): " + std::string(stereoSplitEnabled_ ? "ON" : "OFF"), "STEREO");
	menuGroupEntries.emplace_back("Swap left/right eyes: " + std::string(stereoSwapEyes_ ? "ON" : "OFF"), "SWAP");
	menuGroupEntries.emplace_back("Refresh device list", "REFRESH");"""

menu_handler = """if (menuEntryUrl == "STEREO")
						{
							stereoSplitEnabled_ = !stereoSplitEnabled_;
							applicationState_ = AS_ENUMERATE_CAMERAS;
						}
						else if (menuEntryUrl == "SWAP")
						{
							stereoSwapEyes_ = !stereoSwapEyes_;
							applicationState_ = AS_ENUMERATE_CAMERAS;
						}
						else if (menuEntryUrl == "REFRESH")"""

glue = """
	updateStereoCamera();
}

void ExternalCameraApplication::onButtonPressed("""

appended = """

void ExternalCameraApplication::onAddCompositorBackLayers(XrCompositorLayerUnions& xrCompositorLayerUnions)
{
	VRNativeApplicationAdvanced::onAddCompositorBackLayers(xrCompositorLayerUnions);

	if (!stereoSplitEnabled_ || !liveVideo_ || !stereoCameraLayer_.isValid())
	{
		return;
	}

	// 2 meters in front of the user, the same place as the normal camera window
	const XrPosef pose = {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, -2.0f}};

	// locked with the headset, or anchored in the world (same switch as for the normal camera window)
	const XrSpace space = anchorCameraInWorld_ ? baseSpace() : xrSpaceView_.object();

	for (const bool displayLeftEye : {true, false})
	{
		xrCompositorLayerUnions.emplace_back();

		if (!stereoCameraLayer_.fillQuad(xrCompositorLayerUnions.back().xrCompositionLayerQuad_, displayLeftEye, stereoSwapEyes_, space, pose, 1.0f))
		{
			xrCompositorLayerUnions.pop_back();
		}
	}
}

void ExternalCameraApplication::updateStereoCamera()
{
	if (!stereoSplitEnabled_ || !liveVideo_ || !liveVideo_->isStarted())
	{
		return;
	}

	const FrameRef frame = liveVideo_->frame();

	if (frame && frame->isValid())
	{
		stereoCameraLayer_.update(XrSession(xrSession_), frame.operator->());
	}
}
"""

cpp = base + "ExternalCameraApplication.cpp"

patch(cpp, [
    ("menu entries", 'menuGroupEntries.emplace_back("Refresh device list", "REFRESH");', menu_entries),
    ("menu handler", 'if (menuEntryUrl == "REFRESH")', menu_handler),
    (
        "hide the normal camera window in stereo mode",
        "if (renderingTransformCamera_ && !renderingTransformCamera_->visible())",
        "if (renderingTransformCamera_ && !renderingTransformCamera_->visible() && !stereoSplitEnabled_)",
    ),
    (
        "release",
        "\trenderingTextProperties_.release();\n",
        "\trenderingTextProperties_.release();\n"
        "\n"
        "\tstereoCameraLayer_.release();\n",
    ),
    ("onPreRender end", "}\n\nvoid ExternalCameraApplication::onButtonPressed(", glue),
])

s = open(cpp).read()
s = s.rstrip("\n") + "\n" + appended
open(cpp, "w").write(s)

print("stereo camera patch applied")
