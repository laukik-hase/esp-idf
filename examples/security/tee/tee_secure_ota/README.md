| Supported Targets | ESP32-S3 |
| ----------------- | -------- |

## TEE OTA Demo

### Hardware

- ESP32-S3 based development board

### Configure

Open the project configuration menu with `idf.py menuconfig`.

- Set the Wi-Fi SSID and password at `(Top) → Example Connection Configuration → WiFi SSID / WiFi Password`


### Build and Flash

```
idf.py set-target esp32s3
idf.py build
idf.py flash monitor
```

### OTA Update your device
- Use console commands to perform OTA for the TEE app as well as the IDF app: `tee_ota <img_url>` or `user_ota <img_url`
- The example uses the ESP-IDF certificate bundle by default, so you can host your image online and download it directly.
