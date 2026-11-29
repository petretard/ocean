"""
Patches the ExternalCamera demo so that it lays a world-fixed grid of thin lines over the real surfaces, built from the Quest depth sensor.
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


for needed in ("DepthContour2.h", "DepthContour2.cpp"):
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
        '#include "application/ocean/demo/media/externalcamera/quest/DepthContour2.h"\n',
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
        "\t\t * Updates the world-fixed depth grid, called every frame.\n"
        "\t\t */\n"
        "\t\tvoid updateDepthGrid(const XrTime& xrPredictedDisplayTime, const Ocean::Timestamp& predictedDisplayTime);\n",
    ),
    (
        "header members",
        "\t\tOcean::Timestamp disabledCustomExposureDurationTimestamp_;\n",
        "\t\tOcean::Timestamp disabledCustomExposureDurationTimestamp_;\n"
        "\n"
        "\t\t/// The depth provider and grid line generator.\n"
        "\t\tDepthGrid depthGrid_;\n"
        "\n"
        "\t\t/// True, once the scene (depth) permission has been granted.\n"
        "\t\tbool depthPermissionGranted_ = false;\n"
        "\n"
        "\t\t/// True, once the depth provider has been initialized (or tried to).\n"
        "\t\tbool depthInitializeAttempted_ = false;\n"
        "\n"
        "\t\t/// The world-fixed line grid on the real surfaces.\n"
        "\t\tOcean::Rendering::TransformRef renderingTransformGrid_;\n"
        "\n"
        "\t\t/// The vertices of the grid lines, updated every frame.\n"
        "\t\tOcean::Rendering::VertexSetRef renderingVertexSetGrid_;\n",
    ),
])

# ---------------------------------------------------------------- source

mesh_block = """	scene->addChild(renderingTransform_);

	// the world-fixed depth grid: thin white lines lying on the real surfaces, updated every frame from the depth sensor
	{
		// three vertices per line segment slot (a, b, b); the first two slots span a large volume so that the object is never culled because of a tiny initial bounding box
		Vectors3 gridVertices(size_t(DepthGrid::contourSlotCount_) * 3u, Vector3(0, 0, 0));

		for (size_t n = 0; n < 3; ++n)
		{
			gridVertices[n] = Vector3(-10, -10, -10);
			gridVertices[3 + n] = Vector3(10, 10, 10);
		}

		Rendering::TriangleFaces gridFaces;
		gridFaces.reserve(DepthGrid::contourSlotCount_);

		for (unsigned int n = 0u; n < DepthGrid::contourSlotCount_; ++n)
		{
			gridFaces.emplace_back(n * 3u, n * 3u + 1u, n * 3u + 2u);
		}

		renderingTransformGrid_ = Rendering::Utilities::createLines(*engine_, gridVertices, gridFaces, RGBAColor(1.0f, 1.0f, 1.0f), Scalar(1), RGBAColors(), nullptr, nullptr, nullptr, &renderingVertexSetGrid_);

		if (renderingTransformGrid_)
		{
			scene->addChild(renderingTransformGrid_);
		}
		else
		{
			Log::error() << "Failed to create the depth grid lines";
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
	if (!depthPermissionGranted_ || !engine_ || !renderingVertexSetGrid_)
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

	if (!depthGrid_.update(engine_, baseSpace(), xrPredictedDisplayTime))
	{
		return;
	}

	Vectors3 gridVertices;

	if (depthGrid_.createContourVertices(gridVertices, 0.3f))
	{
		renderingVertexSetGrid_->setVertices(gridVertices);
	}

	// once every few seconds: the depth parameters, helps to check the distances
	static unsigned int depthLogCounter = 0u;

	if (++depthLogCounter % 300u == 0u)
	{
		Log::info() << depthGrid_.debugInfo();
	}
}
"""

cpp = base + "ExternalCameraApplication.cpp"

patch(cpp, [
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
    ("grid mesh", "\tscene->addChild(renderingTransform_);\n", mesh_block),
    (
        "release",
        "\trenderingTextProperties_.release();\n",
        "\trenderingTextProperties_.release();\n"
        "\n"
        "\trenderingTransformGrid_.release();\n"
        "\trenderingVertexSetGrid_.release();\n",
    ),
    ("onPreRender end", "}\n\nvoid ExternalCameraApplication::onButtonPressed(", glue),
])

s = open(cpp).read()
s = s.rstrip("\n") + "\n" + appended
open(cpp, "w").write(s)

print("depth grid patch applied")
