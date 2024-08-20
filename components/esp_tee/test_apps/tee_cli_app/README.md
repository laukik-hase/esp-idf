| Supported Targets | ESP32-C6 |
| ----------------- | -------- |

# TEE CLI Application: Secure Services Demonstration

## Building

```bash
idf.py set-target <TARGET>
idf.py build
```

## Running the app manually

```bash
idf.py -p <PORT> flash monitor
```

## Usage

- Use console commands to execute the secure services - following are the available services.

### Over-the-Air updates

```
wifi_connect  [--timeout=<t>] <ssid> [<pass>]
  Join WiFi AP as a station
  --timeout=<t>  Connection timeout, ms
        <ssid>  SSID of AP
        <pass>  PSK of AP

tee_ota  <url>
  Initiate TEE app OTA
         <url>  URL for fetching the update

user_ota  <url>
  Initiate User app OTA
         <url>  URL for fetching the update
```

#### HTTPS Server for hosting the OTA update

<details>
  <summary><b>Sample script for starting a local HTTPS server</b></summary>

```python
import http.server
import ssl
import socket
import argparse
import sys

# python https_server.py --help
# usage: https_server.py [-h] --certfile CERTFILE --keyfile KEYFILE [--port PORT]
#
# Start a local HTTPS server.
#
# options:
#   -h, --help           show this help message and exit
#   --certfile CERTFILE  Path to the SSL certificate file (cert.pem)
#   --keyfile KEYFILE    Path to the SSL key file (key.pem)
#   --port PORT          Port number to bind the server to (default: 4443)
#
# E.g., python https_server.py --certfile test_certs/server_cert.pem  --keyfile test_certs/server_key.pem --port 8070

# Get the local machine's network IP address
def get_local_addr() -> str:
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(('8.8.8.8', 80))  # Connect to a remote server to get the network IP
        local_addr = s.getsockname()[0]
    finally:
        s.close()
    return local_addr

# Main function
def main():
    # Parse command-line arguments
    parser = argparse.ArgumentParser(description='Start a local HTTPS server.')
    parser.add_argument('--certfile', required=True, help='Path to the SSL certificate file (cert.pem)')
    parser.add_argument('--keyfile', required=True, help='Path to the SSL key file (key.pem)')
    parser.add_argument('--port', type=int, default=4443, help='Port number to bind the server to (default: 4443)')
    args = parser.parse_args()

    # Get the network IP address
    local_ip = get_local_addr()

    # Define the server address and port
    server_address = (local_ip, args.port)

    # Create a simple request handler
    Handler = http.server.SimpleHTTPRequestHandler

    # Create the HTTP server
    httpd = http.server.HTTPServer(server_address, Handler)

    # Create an SSL context
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(certfile=args.certfile, keyfile=args.keyfile)

    # Wrap the server's socket with the SSL context
    httpd.socket = context.wrap_socket(httpd.socket, server_side=True)

    # Print the server address for clients to use
    print(f'Server is running at: https://{local_ip}:{args.port}')
    print('Press [Ctrl+C] to shut down the server')

    # Start the server
    try:
        httpd.serve_forever()
    except KeyboardInterrupt:
        print('\nShutting down the server...')
        httpd.shutdown()
        sys.exit(0)

# Run the main function
if __name__ == "__main__":
    main()
```
</details>

### Attestation

```
tee_att_info
  Dump the TEE-generated entity attestation token
```

### Secure Storage

```
get_msg_sha256  <msg>
  Get the SHA256 digest for the given message
         <msg>  Message for SHA256 digest calculation

tee_sec_stg  <slot_id> <msg_sha256>
  Execute the TEE secure storage example workflow -
  1. Create and securely store a ecdsa-secp256r1 keypair in a protected memory
  space i.e. the secure storage partition
  2. Sign a message in the TEE (given its digest) using the ECDSA keypair
  stored in the given slot ID
  3. Retrieve the ECDSA public key in the given slot ID and verify the
  signature in the REE
     <slot_id>  TEE Secure storage slot storing the ecdsa-secp256r1 keypair
  <msg_sha256>  SHA256 digest of the message to be signed and verified
```

### Help menu

```
help  [<string>] [-v <0|1>]
  Print the summary of all registered commands if no arguments are given,
  otherwise print summary of given command.
      <string>  Name of command
  -v, --verbose=<0|1>  If specified, list console commands with given verbose level

```

# Running the app through `pytest`

```bash
pytest --target <TARGET>
```
