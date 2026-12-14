"""
Adds an automatic firmware loader for the PlayStation 4/5 camera to Ocean's Android USB manager.

The camera boots as a bare USB device (05a9:0580 "USB Boot") and only becomes a UVC camera (05a9:058c) after a firmware
has been uploaded. The firmware is lost every time the camera loses power, so the loader watches the USB devices while
the app runs and uploads the firmware whenever it sees the camera in boot mode.

The firmware itself is not part of this patch: the file 'ps4_camera_firmware.bin' has to be packaged as an Android asset
(the workflow copies it from the repository root).

Run from the repository root.
"""
import sys

path = "impl/ocean/system/usb/android/OceanUSBManager.java"

hook_anchor = "\t\t\tstaticManager_ = this;\n"
class_anchor = "\tstatic private OceanUSBManager staticManager_ = null;\n}"

loader_class = r'''	static private OceanUSBManager staticManager_ = null;

	/**
	 * Uploads the firmware to a PlayStation 4/5 camera which is connected as an "OmniVision USB Boot" device (05a9:0580).
	 * The firmware is lost whenever the camera loses power, so this is repeated every time the camera shows up in boot mode.
	 *
	 * The protocol is the one of OrbisEyeCam (firmware_upload()) and of the ps4eye python script:
	 * the firmware is sent in chunks of 512 bytes with vendor control transfers (bmRequestType 0x40, bRequest 0x00),
	 * wValue is the offset inside of a 64 KiB window (starting with 0), wIndex the number of the window (starting with 0x14),
	 * finally the byte 0x5b is sent to wValue 0x2200 / wIndex 0x8018, this makes the camera restart with the new firmware.
	 */
	static class PS4CameraFirmwareLoader
	{
		static final int VENDOR_ID = 0x05A9;
		static final int PRODUCT_ID_BOOT = 0x0580;

		static final String FIRMWARE_ASSET = "ps4_camera_firmware.bin";
		static final String ACTION_PERMISSION = "com.meta.ocean.system.usb.android.ACTION_PS4_CAMERA_PERMISSION";
		static final String TAG = "PS4CamLoader";

		static final int CHUNK_SIZE = 512;

		/// The time between two checks for the camera, in milliseconds.
		static int pollIntervalMs_ = 1500;

		/// True, once the loader has been started.
		static boolean started_ = false;

		static synchronized void start(final Context context, final UsbManager usbManager)
		{
			if (started_ || context == null || usbManager == null)
			{
				return;
			}

			final byte[] firmware = readFirmware(context);

			if (firmware == null || firmware.length < 1024)
			{
				Log.i(TAG, "No firmware asset '" + FIRMWARE_ASSET + "' in the app, the PlayStation camera loader is not active");
				return;
			}

			started_ = true;

			Log.i(TAG, "PlayStation camera loader active, firmware has " + firmware.length + " bytes");

			// the answer of the permission dialog is only logged, the watching thread notices the permission by itself
			BroadcastReceiver receiver = new BroadcastReceiver()
			{
				@Override
				public void onReceive(Context receiverContext, Intent intent)
				{
					Log.i(TAG, "USB permission answer for the camera: granted=" + intent.getBooleanExtra(UsbManager.EXTRA_PERMISSION_GRANTED, false));
				}
			};

			IntentFilter filter = new IntentFilter(ACTION_PERMISSION);

			if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU)
			{
				context.registerReceiver(receiver, filter, Context.RECEIVER_NOT_EXPORTED);
			}
			else
			{
				context.registerReceiver(receiver, filter);
			}

			Thread thread = new Thread(new Runnable()
			{
				@Override
				public void run()
				{
					watch(context, usbManager, firmware);
				}
			}, "PS4CameraFirmwareLoader");

			thread.setDaemon(true);
			thread.start();
		}

		static byte[] readFirmware(Context context)
		{
			java.io.InputStream stream = null;

			try
			{
				stream = context.getAssets().open(FIRMWARE_ASSET);

				java.io.ByteArrayOutputStream buffer = new java.io.ByteArrayOutputStream();
				byte[] block = new byte[8192];

				int count = stream.read(block);

				while (count > 0)
				{
					buffer.write(block, 0, count);
					count = stream.read(block);
				}

				return buffer.toByteArray();
			}
			catch (java.io.IOException exception)
			{
				return null;
			}
			finally
			{
				try
				{
					if (stream != null)
					{
						stream.close();
					}
				}
				catch (java.io.IOException exception)
				{
					// nothing to do
				}
			}
		}

		static void watch(Context context, UsbManager usbManager, byte[] firmware)
		{
			// the name of the boot device which has been handled (successfully, or given up), so that it is not handled twice
			String handledDeviceName = null;

			boolean permissionRequested = false;
			int failures = 0;

			while (true)
			{
				try
				{
					UsbDevice bootDevice = null;

					for (UsbDevice device : usbManager.getDeviceList().values())
					{
						if (device.getVendorId() == VENDOR_ID && device.getProductId() == PRODUCT_ID_BOOT)
						{
							bootDevice = device;
							break;
						}
					}

					if (bootDevice == null)
					{
						// the camera is gone, or it already runs as a UVC camera: ready for the next time
						handledDeviceName = null;
						permissionRequested = false;
						failures = 0;
					}
					else if (!bootDevice.getDeviceName().equals(handledDeviceName))
					{
						if (usbManager.hasPermission(bootDevice))
						{
							if (upload(usbManager, bootDevice, firmware))
							{
								handledDeviceName = bootDevice.getDeviceName();
							}
							else
							{
								++failures;

								if (failures >= 3)
								{
									Log.e(TAG, "Giving up, replug the camera to try again");
									handledDeviceName = bootDevice.getDeviceName();
								}
							}
						}
						else if (!permissionRequested)
						{
							permissionRequested = true;

							Log.i(TAG, "PlayStation camera in boot mode found, asking for USB permission");

							Intent intent = new Intent(ACTION_PERMISSION);
							intent.setPackage(context.getPackageName());

							final int mutableFlag = Build.VERSION.SDK_INT >= Build.VERSION_CODES.S ? PendingIntent.FLAG_MUTABLE : 0;

							usbManager.requestPermission(bootDevice, PendingIntent.getBroadcast(context, 0, intent, mutableFlag));
						}
					}

					Thread.sleep(pollIntervalMs_);
				}
				catch (InterruptedException exception)
				{
					return;
				}
				catch (Exception exception)
				{
					Log.e(TAG, "Unexpected problem while watching for the PlayStation camera", exception);

					try
					{
						Thread.sleep(3000);
					}
					catch (InterruptedException interrupted)
					{
						return;
					}
				}
			}
		}

		static boolean upload(UsbManager usbManager, UsbDevice device, byte[] firmware)
		{
			UsbDeviceConnection connection = usbManager.openDevice(device);

			if (connection == null)
			{
				Log.e(TAG, "Failed to open the PlayStation camera");
				return false;
			}

			try
			{
				Log.i(TAG, "Uploading " + firmware.length + " bytes of firmware to " + device.getDeviceName());

				int value = 0;
				int index = 0x14;

				int offset = 0;

				while (offset < firmware.length)
				{
					final int size = Math.min(CHUNK_SIZE, firmware.length - offset);

					final int transferred = connection.controlTransfer(0x40, 0x00, value, index, firmware, offset, size, 2000);

					if (transferred != size)
					{
						Log.e(TAG, "Firmware upload failed at byte " + offset + " (transferred " + transferred + " of " + size + ")");
						return false;
					}

					offset += size;

					value += CHUNK_SIZE;

					if (value >= 0x10000)
					{
						value = 0;
						index += 1;
					}
				}

				// this command restarts the camera with the new firmware, so its answer may never arrive
				byte[] startCommand = new byte[] {0x5b};

				final int result = connection.controlTransfer(0x40, 0x00, 0x2200, 0x8018, startCommand, 0, 1, 2000);

				Log.i(TAG, "Firmware uploaded (start command result " + result + "), the camera restarts as a UVC camera in a few seconds");

				return true;
			}
			finally
			{
				connection.close();
			}
		}
	}
}'''

s = open(path).read()

for name, anchor in (("hook", hook_anchor), ("end of class", class_anchor)):
    if s.count(anchor) != 1:
        print("anchor not found (or not unique): " + name + " in " + path)
        sys.exit(1)

s = s.replace(hook_anchor, hook_anchor + "\n\t\t\tPS4CameraFirmwareLoader.start(context, usbManager_);\n", 1)
s = s.replace(class_anchor, loader_class, 1)

open(path, "w").write(s)

print("firmware loader patch applied")
