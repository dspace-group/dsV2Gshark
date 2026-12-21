# dSPACE V2Gshark Wireshark Plugin
[![Release](https://img.shields.io/github/v/release/dspace-group/dsV2Gshark?label=release)](https://github.com/dspace-group/dsV2Gshark/releases)
[![dSPACE](https://img.shields.io/badge/-OpenSource%20powered%20by%20dSPACE-blue)](https://www.dspace.com/)
[![Ask DeepWiki](https://deepwiki.com/badge.svg)](https://deepwiki.com/dspace-group/dsV2Gshark)

> [!IMPORTANT]
**Wireshark 5.0 is currently not supported. We recommend to use the latest Wireshark 4.x release for now. A fix will be available in the next few weeks.**

This Wireshark plugin allows to analyze and decode packets between electric vehicles (EV) and charging stations (EVSE), also known as V2G messages.  

![ISO 15118-2 Overview](Images/WS_ISO15118_2_Overview.png)

## Overview
- Supports decoding of:
    - V2GTP layer (Vehicle to Grid Transport Protocol)
    - SAP messages (Supported App Protocol)
    - SDP messages (SECC Discovery Protocol)
    - DIN 70121  messages
    - ISO 15118-2 messages
    - ISO 15118-20 messages (preliminary support)
    - Battery Data Exchange messages (VAS Korea)
- Additional analysis features:
    - Validation of V2G messages according to XSD specification
    - Certificate information details for Plug & Charge (PnC)
    - Live TLS decryption <small>(requires secret disclosure)</small>
    - Extended charging diagnostics via HomePlug AV packets for sniffer and debug packets
        - support of dSPACE SCS diagnostic packets
        - CM_VALIDATE.REQ Info column shows Step 1 for unicast and Step 2 for broadcast destinations
    - Validation of Battery Data Exchange Protocol data format
- Automatic schema detection
    - Detect schema automatically in case of missing SDP or SAP
- Color filter for V2G packets
- Filter buttons for V2G packets
- Wireshark I/O Graph support for V2G packets
- Example PCAPs of charging sessions

## Hands-On: Analyzing EV-EVSE Communication with a PLC Sniffer

To analyze the communication between an electric vehicle (EV) and a charging station (EVSE), you can use a Power Line Communication (PLC) sniffer such as the **VertexCom MST216D CCS Sniffer** in combination with **Wireshark** and the **dsV2Gshark plugin**.

### Required Hardware

- PC (Windows / Linux / Mac)
- PLC Sniffer (e.g., VertexCom MST216D CCS Sniffer)
  - can be connected either directly to the CP line or use the inductive transmission to sniff the PLC signal. This can be done by using an inductive coupler or even by wrapping the signal line around the charging cable.
  - **not required if you have a direct Ethernet interface to the EVCC or SECC available (e.g., in a development environment)**.
- EV and EVSE (or simulation environment)
  - for TLS encrypted charging sessions, a TLS secret disclosure is required. See [Live TLS Decryption](#live-tls-decryption) for more details.

### Step-by-Step Guide

1. Install Wireshark (64-bit) and the dsV2Gshark plugin.
1. Connect the PLC sniffer to the CP (Control Pilot) line of the charging cable, e.g., using an inductive coupler.
1. Ensure the sniffer is powered and connected to your PC via Ethernet.
1. Start Wireshark and capture on the Ethernet interface connected to the PLC sniffer.
1. Start a charging session.

## Features

### Live TLS Decryption
> [!IMPORTANT]
To decrypt a TLS session, you need a compatible device (like the dSPACE DS5366) that is capable of disclosing the TLS secret during or after the handshake. Please note that this feature is not available on productive devices. It is not possible to decrypt regular TLS sessions.  
If a session with a disclosed TLS secret was recorded without dsV2Gshark being installed, you can still decrypt the data by installing dsV2Gshark afterwards.

The plugin processes a TLS master secret disclosure packet after handshake to decode the following V2G session.  
The disclosure message is a UDP packet within the source port range 49152-65535 containing the ASCII string `CLIENT_RANDOM <32-byte client random> <48-byte master secret>` as payload data (TLS 1.2). This disclosure message has to be sent from one of the communication partners in a testing environment.  
For TLS 1.3 decryption you have to provide different secrets: `CLIENT_HANDSHAKE_TRAFFIC_SECRET`, `SERVER_HANDSHAKE_TRAFFIC_SECRET`, `EXPORTER_SECRET`, `CLIENT_TRAFFIC_SECRET_<number>`, `SERVER_TRAFFIC_SECRET_<number>`. You can send one UDP packet for each secret or combine the secrets in one UDP packet (separated by line breaks).  
> [!NOTE]
In order to autodecrypt charging sessions using non-GUI versions of Wireshark (e.g. tshark), the full PCAP must be parsed twice. This is because there is no matching redissection trigger available in the Wireshark API.

### Wireshark I/O Graph
This optional feature updates the Wireshark I/O Graph preferences to display a V2G session. The graph can be accessed via 'Statistics' -> 'I/O Graphs' (shortcut: Alt + S + I).  
The graph displays the data in 1 second intervals. This can be changed using the drop down menu at the bottom.  
To simplify the visualisation, some V2G related signals (e.g., MaxVoltage) are disabled by default. They can be enabled using the check boxes in the selection view.  
Click on a packet in the graph to inspect it in the Wireshark main window. Press the SPACE key to activate a helper line on the graph if you need more precision.

## Requirements
- Wireshark (64 bit) 3.5.0 or higher
- Operating Sytems:
    - Windows 7 or higher
    - Linux x64 (see [Limitations](#limitations))
    - macOS (tested on Apple Silicon and macOS Sequoia 15.6)

## Installation notes
- The installer can be downloaded from [GitHub Releases](https://github.com/dspace-group/dsV2Gshark/releases/latest). The setup is signed by "dSPACE SE & Co. KG.".
- To use the plugin without installer, download the zipped files from [GitHub Releases](https://github.com/dspace-group/dsV2Gshark/releases/latest) and copy its content manually into your Wireshark installation or into your personal plugin directory (Windows: %appdata%/wireshark/, Linux and macOS: ~/.local/lib/wireshark/). To activate the filter buttons, color filter and I/O Graph in this case, you have to import and activate the dsV2Gshark_profile.zip as Wireshark profile.
- If Wireshark auto-update is enabled, it is recommended to install the plugin in local install mode without admin privileges.
- Not compatible with other V2G dissector plugins. Please uninstall these plugins before installing dsV2Gshark.
- Not compatible with 32 bit versions of Wireshark.
- Updates of the plugin can be performed directly without uninstalling the old version.
- Supports normal and portable version of Wireshark
- Optionally, a Wireshark Profile will be added which handles the filter buttons, color filters and I/O Graph. This profile is automatically activated after installation. You can change the current profile in the bottom right corner (shortcut: Ctrl + Shift + A).

## Building from source

> [!NOTE]
Precompiled archives are available at [GitHub Releases](https://github.com/dspace-group/dsV2Gshark/releases/latest). However, building from source may be needed for platform-specific requirements, custom configurations, or if precompiled binaries are not available for your system.

1. Install prerequisites
   - All platforms: GNU Make and the standard shell utilities (`sh`, `awk`, and core utilities).
   - Windows: 64-bit Wireshark, MinGW-w64 (`gcc`, `g++`, `windres`) and Git Bash utilities.
   - Linux / WSL: `sudo apt install make gcc g++` (or equivalent for your distro).
   - macOS: Xcode command line tools. v2gLib uses Lua and GnuTLS of Wireshark at runtime.
2. Build the v2g library from `V2G_Libraries/v2gLib`
   - Windows: `.\build_for_ws.bat "C:\Program Files\Wireshark"`
   - Linux: `sh ./build_all_linux.sh`
   - macOS: `sh ./build_macos.sh`
   - The Windows script builds the configured Lua ABIs found in the specified installation. Linux and macOS build all configured ABIs for their platform.
   - To build one ABI, use Make directly, e.g. `make -f makefile_linux LUA_ABI=55` or `make LUA_ABI=54` on Windows.
3. Optional: Build the Battery Data Exchange library. Requires [Rust](https://www.rust-lang.org/tools/install) to be installed.
   ```
   cd V2G_Libraries/battery-data-exchange
   cargo xtask ci all
   ```
4. Install the plugin
   - From the repository root, run `sh ./scripts/package-wireshark.sh linux` (or use `windows` or `macos`) to stage the configured decoders, plugins and notices in `dist/<platform>`. The staging directory is replaced on each run.
   - For a full installation, copy the contents of `dist/<platform>` as described under [Installation notes](#installation-notes).
5. Add a Lua version
   - Add a row to [lua-versions.conf](./lua-versions.conf) and [refresh the vendored headers and notices](./V2G_Libraries/Third_Party/lua/README.md). Set Battery to `yes` if the battery decoder supports the ABI, otherwise `no`. A new ABI may require upstream `mlua` support or C API changes.


## Limitations
- ISO 15118-20 is not fully supported yet
    - please let us know if you encounter incorrectly decoded packets
- Linux/Mac OS
    - No installer, see [Installation Notes](#installation-notes). Make sure you have read permissions for all files.
    - dsV2Gshark profile (Filter buttons, color filters, I/O graph) must be added manually
    - released libraries have been built with Ubuntu 22.04

## Support
- If you encounter any problems, feel free to open an issue or contact us at support@dSPACE.de
- We appreciate all contributions, from reporting bugs to implementing new features

## Further notes
- This plugin was built with Wireshark 4.2.6, 4.6.7 and 5.0.0
- The EXI decoding is based on [cbExiGen](https://github.com/EVerest/cbexigen)

## Troubleshooting
- When sniffing V2G communication, lost packets may occur, which cause corrupted TCP/TLS sessions. In that case, it may help to activate the option to ignore Message Authentication Code (MAC) check failures in the Wireshark TLS protocol settings.  
    This option can be found under Wireshark Preferences - Protocols - TLS


## Screenshots
### Message Inspection
![ISO 15118-2 CurrentDemand](Images/WS_ISO15118_2_CurrentDemand.png)
### Certificate Details
![ISO 15118-2 Certificates](Images/WS_ISO15118_2_Certificate.png)
### Message Validation
![ISO 15118-20 Message Validation](Images/WS_ISO15118_20_MsgValidation.png)
### Certificate Check
![ISO 15118-2 Certificate Check](Images/WS_ISO15118_2_Cert_Error.png)
### Live TLS Decryption
![ISO 15118-2 Live TLS](Images/WS_ISO15118_2_LiveTLS.png)
### Filter Buttons
![Filter Buttons](Images/WS_FilterButtons.png)
### Wireshark I/O Graph
![I/O Graph](Images/IO_Graph.png)
### HomePlug AV Low-Level Communication Sniffer Dissection
![I/O Graph](Images/HPAV_LLC_AC.png)
### SCS Diagnostic Messages
![SCS Diagnostic](Images/SCS_Diagnostic.png)
### Battery Data Exchange (VAS Korea) Dissection and Validation
![Battery Data Exchange](Images/WS_BatteryDataExchange.png)
### V2G Example Traces
![Battery Data Exchange](Images/V2G_Examples.png)


