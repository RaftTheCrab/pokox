# End User License Agreement (EULA)

**Effective Date:** `2026-12-03`  
**Last Updated:** `2026-12-03`  
**Version:** `1.0`

This End User License Agreement ("**EULA**") is a legal agreement between you and **Project Poko** ("**PokoX**", "**we**", "**us**", or "**our**") governing your installation and use of the **PokoX** player client, **Poko Studio** creator toolset, **Poko Mod** moderation client, and the bundled **Mute** runtime and engine libraries (collectively, the "**Software**").

By downloading, installing, or running the Software, you agree to be bound by this EULA and the [Terms of Service](ToS.md).

---

## 1. License Grant

Subject to your compliance with this EULA and the [Terms of Service](ToS.md), Project Poko grants you a personal, limited, non-exclusive, non-transferable, non-sublicensable, revocable license to:

1. Download, install, and run **PokoX** on compatible Windows and Android devices you own or control for playing games;
2. Download, install, and run **Poko Studio** to create, test, package, and publish games and assets for the Platform; and
3. If explicitly authorized and elevated as a moderator, run **Poko Mod** strictly in accordance with the [Moderator Code of Conduct](Moderator-Code-of-Conduct.md).

---

## 2. License Restrictions

Except as expressly permitted by this EULA, an applicable open-source license, or non-waivable applicable law (including statutory interoperability or decompilation rights under the EU Software Directive 2009/24/EC or equivalent local laws), you may **not**:

1. Reverse engineer, decompile, disassemble, or attempt to circumvent the **authority validator**, version signature verification, or `.pkB` schema enforcement mechanisms;
2. Modify, bypass, or tamper with client integrity checks, capability audits, or sandbox boundaries;
3. Extract, rip, or redistribute bundled runtime assets, character models, or third-party user `.pkx` packages outside the Platform without authorization from the respective rights holder;
4. Rent, lease, lend, sell, or sublicense access to the Software; or
5. Use the Software in violation of the [Community Guidelines](Community-Guidelines.md) or applicable law.

*Note on Architecture:* Client-side integrity checks are advisory; server-side authority validation is the authoritative enforcement point.

---

## 3. Third-Party and Open-Source Components

1. The Software incorporates third-party open-source libraries and assets governed by their respective licenses, including:
   - **SDL3**
   - **DiligentCore**
   - **Dear ImGui**
   - **egui / eframe**
   - **spdlog**
   - **Catch2**
   - **Basis Universal**
   - **Opus**
   - **musl math**
   - **Unicode 15.1 UCD**
   - **OFL Fonts:** Noto Sans, DejaVu Sans Mono
2. Proprietary system fonts such as Segoe UI and Tahoma are **not** bundled with the Software.
3. A complete third-party license inventory and full license texts ship with each Software release (and are accessible via the release `THIRD-PARTY-NOTICES` file and the in-app **About** menu). To the extent any open-source license conflicts with this EULA, the open-source license controls with respect to that component.

---

## 4. Updates and Patching

1. **Windows:** The Software self-updates from a cryptographically signed manifest and direct release URL, with a Cloudflare R2 mirror. If signature or hash verification fails, the updater automatically falls back to the last known-good binary.
2. **Android:** Updates are distributed through the standard Android APK / store installation flow.
3. You acknowledge that certain updates may be required to continue accessing online Platform services.

---

## 5. Ownership

The Software is licensed, not sold. Project Poko and its licensors retain all right, title, and interest in and to the Software, including all intellectual property rights not expressly granted to you.

---

## 6. Termination

This license is effective until terminated. Your rights under this EULA terminate automatically without notice if you fail to comply with its terms, or if your account is suspended or terminated under the [Terms of Service](ToS.md). Upon termination, you must cease all use of the Software and uninstall it. Account ledger and audit records are preserved in accordance with the [Privacy Policy](Privacy-Policy.md).

---

## 7. Disclaimer of Warranties & Limitation of Liability

THE SOFTWARE IS PROVIDED **"AS IS"**, WITHOUT WARRANTY OF ANY KIND. TO THE MAXIMUM EXTENT PERMITTED BY LAW, Project Poko DISCLAIMS ALL WARRANTIES AND LIMITS LIABILITY TO THE FULLEST EXTENT SET FORTH IN SECTIONS 7 AND 8 OF THE [TERMS OF SERVICE](ToS.md).

---

## 8. Export Controls, Governing Law, and Contact

You may not download, use, or export the Software in violation of applicable export-control or sanctions laws. This EULA is governed by the laws of the **Republic of the Philippines**, subject to mandatory regional consumer protections as set forth in Section 11 of the [Terms of Service](ToS.md). Questions regarding this EULA may be directed to `legal@pokox.dpdns.org`.
