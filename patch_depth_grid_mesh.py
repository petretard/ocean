"""
Patches the ExternalCamera demo so that it lays a world-locked grid over the real surfaces, built from the Quest depth sensor.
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


for needed in ("DepthGridMesh.h", "DepthGridMesh.cpp"):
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
        '#include "application/ocean/demo/media/externalcamera/quest/DepthGridMesh.h"\n',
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
        "\t\t * Updates the world-locked depth grid, called every frame.\n"
        "\t\t */\n"
        "\t\tvoid updateDepthGrid(const XrTime& xrPredictedDisplayTime, const Ocean::Timestamp& predictedDisplayTime);\n",
    ),
    (
        "header members",
        "\t\tOcean::Timestamp disabledCustomExposureDurationTimestamp_;\n",
        "\t\tOcean::Timestamp disabledCustomExposureDurationTimestamp_;\n"
        "\n"
        "\t\t/// The depth provider and surface mesh generator.\n"
        "\t\tDepthGrid depthGrid_;\n"
        "\n"
        "\t\t/// True, once the scene (depth) permission has been granted.\n"
        "\t\tbool depthPermissionGranted_ = false;\n"
        "\n"
        "\t\t/// True, once the depth provider has been initialized (or tried to).\n"
        "\t\tbool depthInitializeAttempted_ = false;\n"
        "\n"
        "\t\t/// The world-locked mesh showing the grid on the real surfaces.\n"
        "\t\tOcean::Rendering::TransformRef renderingTransformGrid_;\n"
        "\n"
        "\t\t/// The vertices of the grid mesh, updated every frame.\n"
        "\t\tOcean::Rendering::VertexSetRef renderingVertexSetGrid_;\n",
    ),
])

# ---------------------------------------------------------------- source

mesh_block = """	scene->addChild(renderingTransform_);

	// the world-locked depth grid: a mesh lying on the real surfaces, updated every frame from the depth sensor
	{
		constexpr unsigned int cellCount = DepthGrid::gridColumns_ * DepthGrid::gridRows_;

		// every cell has its own four vertices; the first two initial vertices span a large volume so that the mesh is never culled because of a tiny initial bounding box
		Vectors3 gridVertices(size_t(cellCount) * 4u, Vector3(0, 0, 0));
		gridVertices[0] = Vector3(-10, -10, -10);
		gridVertices[1] = Vector3(10, 10, 10);

		Rendering::TextureCoordinates gridTextureCoordinates;
		gridTextureCoordinates.reserve(size_t(cellCount) * 4u);

		Rendering::TriangleFaces gridFaces;
		gridFaces.reserve(size_t(cellCount) * 2u);

		for (unsigned int n = 0u; n < cellCount; ++n)
		{
			const unsigned int baseIndex = n * 4u;

			// top-left, bottom-left, bottom-right, top-right
			gridTextureCoordinates.emplace_back(Scalar(0), Scalar(1));
			gridTextureCoordinates.emplace_back(Scalar(0), Scalar(0));
			gridTextureCoordinates.emplace_back(Scalar(1), Scalar(0));
			gridTextureCoordinates.emplace_back(Scalar(1), Scalar(1));

			gridFaces.emplace_back(baseIndex, baseIndex + 1u, baseIndex + 2u);
			gridFaces.emplace_back(baseIndex, baseIndex + 2u, baseIndex + 3u);
		}

		// the texture of one cell: a bright border and a fully transparent inside
		Frame gridCellTexture(FrameType(64u, 64u, FrameType::FORMAT_RGBA32, FrameType::ORIGIN_UPPER_LEFT));

		for (unsigned int y = 0u; y < gridCellTexture.height(); ++y)
		{
			uint8_t* row = gridCellTexture.row<uint8_t>(y);

			for (unsigned int x = 0u; x < gridCellTexture.width(); ++x)
			{
				const bool isBorder = x < 3u || x >= 61u || y < 3u || y >= 61u;

				uint8_t* pixel = row + x * 4u;

				pixel[0] = isBorder ? 180u : 0u;
				pixel[1] = isBorder ? 255u : 0u;
				pixel[2] = isBorder ? 255u : 0u;
				pixel[3] = isBorder ? 255u : 0u;
			}
		}

		renderingTransformGrid_ = Rendering::Utilities::createMesh(engine_, gridVertices, gridFaces, RGBAColor(1.0f, 1.0f, 1.0f), Rendering::Normals(), gridTextureCoordinates, std::move(gridCellTexture), Media::FrameMediumRef(), nullptr, nullptr, &renderingVertexSetGrid_);

		if (renderingTransformGrid_)
		{
			scene->addChild(renderingTransformGrid_);
		}
		else
		{
			Log::error() << "Failed to create the depth grid mesh";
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

	if (depthGrid_.createSurfaceVertices(gridVertices))
	{
		renderingVertexSetGrid_->setVertices(gridVertices);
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
