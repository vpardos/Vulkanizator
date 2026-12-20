# Security Policy

## Reporting a Vulnerability

If you discover a security issue in Vulkanizator (for example: path traversal during archive extraction, unsafe DLL installation/deletion outside the target game folder, command injection, or database sync integrity flaws), **please do not open a public issue**.

Instead, report it privately via GitHub Security Advisories ("Report a vulnerability" on the repository Security tab) with:
- A clear description of the issue and affected component.
- Steps to reproduce or a minimal proof of concept.
- Potential impact and suggested fix (if any).

We aim to acknowledge reports within 72 hours and coordinate a fix before public disclosure.

## Supported Versions

Only the latest minor release on the `main` branch receives security fixes.

## Core Security Guarantees

- Releases are downloaded directly over HTTPS from official upstream repositories (`doitsujin/dxvk`, `Ph42oN/dxvk-gplasync`, `HansKristian-Work/vkd3d-proton`, `pal1000/mesa-dist-win`).
- Archive extraction rejects absolute paths and `..` path traversal entries.
- External tools (`tar.exe`, `7z.exe`) and games are launched via argument lists without shell injection.
- `LayerInstaller` refuses to modify Windows system directories and tracks SHA-256 hashes of every file it installs.
- `CompatibilityDatabase` validates downloaded JSON before atomically replacing the local cached database.
