#!/usr/bin/env python3
# Applies the depth dot cloud to ExternalCameraApplication, same style as the
# other patch_*.py scripts this workflow already runs. Run from the repo root,
# after DepthDots.h/.cpp have been copied into the quest app directory.

import re

base = "impl/application/ocean/demo/media/externalcamera/quest/"

# --- AndroidManifest.xml: depth sensing needs USE_SCENE, already added by the
# passthrough step in the workflow, but add it defensively in case this patch
# ever runs standalone/out of order. ---
p = base + "AndroidManifest.xml"
s = open(p).read()
permission_line = '<uses-permission android:name="com.oculus.permission.USE_SCENE" />'
if permission_line not in s:
    anchor = '<uses-feature android:name="android.hardware.vr.headtracking" android:required="false" />'
    assert anchor in s, "manifest anchor not found"
    s = s.replace(anchor, anchor + '\n\t' + permission_line, 1)
    open(p, "w").write(s)

# --- ExternalCameraApplication.h ---
p = base + "ExternalCameraApplication.h"
s = open(p).read()

include_anchor = '#include "ocean/rendering/Transform.h"\n'
assert include_anchor in s, "header include anchor not found"
s = s.replace(include_anchor, include_anchor + '\n#include "DepthDots.h"\n', 1)

extension_decl_anchor = "XrSpace baseSpace() const override;\n"
assert extension_decl_anchor in s, "baseSpace() declaration not found"
extension_decl = (
    "\n\t\t/**\n"
    "\t\t * Returns the names of the necessary OpenXR extensions the application needs.\n"
    "\t\t * @see VRNativeApplication::necessaryOpenXRExtensionNames().\n"
    "\t\t */\n"
    "\t\tStringSet necessaryOpenXRExtensionNames() const override;\n"
)
s = s.replace(extension_decl_anchor, extension_decl_anchor + extension_decl, 1)

member_anchor = "bool anchorCameraInWorld_ = true;\n"
assert member_anchor in s, "member anchor not found"
s = s.replace(member_anchor, member_anchor + "\n\t\t/// Dense depth dot cloud sensing the room via the on-device depth sensor.\n\t\tDepthDotsState depthDotsState_;\n", 1)

open(p, "w").write(s)

# --- ExternalCameraApplication.cpp ---
p = base + "ExternalCameraApplication.cpp"
s = open(p).read()

# necessaryOpenXRExtensionNames() - add before the onFramebufferInitialized definition
init_anchor = "void ExternalCameraApplication::onFramebufferInitialized()\n{\n"
assert init_anchor in s, "onFramebufferInitialized anchor not found"
extension_impl = (
    "ExternalCameraApplication::StringSet ExternalCameraApplication::necessaryOpenXRExtensionNames() const\n"
    "{\n"
    "\tStringSet extensionNames = VRNativeApplicationAdvanced::necessaryOpenXRExtensionNames();\n"
    "\textensionNames.emplace(\"XR_META_environment_depth\");\n"
    "\treturn extensionNames;\n"
    "}\n\n"
)
s = s.replace(init_anchor, extension_impl + init_anchor, 1)

# Init the depth dot cloud once the scene/renderingTransform_ exist
fb_init_anchor = "renderingTransform_->addChild(std::move(textTransform));\n}\n"
occurrences = s.count(fb_init_anchor)
assert occurrences == 1, f"expected exactly one match for onFramebufferInitialized closing anchor, found {occurrences}"
depth_init_call = (
    "renderingTransform_->addChild(std::move(textTransform));\n\n"
    "\t// depth dot cloud (XR_META_environment_depth); inert if unsupported/permission denied\n"
    "\tif (!DepthDots_Init(depthDotsState_, *engine_, renderingTransform_, xrInstance_, xrSession_))\n"
    "\t{\n"
    "\t\tLog::warning() << \"Depth dot cloud unavailable on this build/headset - continuing without it\";\n"
    "\t}\n"
    "}\n"
)
s = s.replace(fb_init_anchor, depth_init_call, 1)

# Shutdown before the scene is cleared
releasing_anchor = "void ExternalCameraApplication::onFramebufferReleasing()\n{\n"
assert releasing_anchor in s, "onFramebufferReleasing anchor not found"
s = s.replace(releasing_anchor, releasing_anchor + "\tDepthDots_Shutdown(depthDotsState_);\n\n", 1)

# Update once per frame, right after the base onPreRender call
preRender_anchor = "VRNativeApplicationAdvanced::onPreRender(xrPredictedDisplayTime, predictedDisplayTime);\n"
assert preRender_anchor in s, "onPreRender anchor not found"
s = s.replace(
    preRender_anchor,
    preRender_anchor + "\n\tDepthDots_Update(depthDotsState_, xrSession_, baseSpace(), xrPredictedDisplayTime);\n",
    1,
)

open(p, "w").write(s)
print("Depth dot cloud patch applied")
