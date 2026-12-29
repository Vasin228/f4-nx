# fo4-nx — Native Nintendo Switch Port Workspace Rules

- All code, docs, `MODLOG.md`, `HANDOFF.md`, and commits stay strictly in English.
- Commit messages must include the build tag (e.g., `fo4-nx (p000-recon): ...`).
- **Legal hygiene**: Never commit `vendor/f4_decomp`, extracted game assets, `.exe`, `.dll`, `.ba2`, `.fos`, `.nro`, `.elf`, or generated game code/shaders to Git. Keep `fo4-nx` strictly source-patch / platform-layer / toolchain-only.
- **Target game pin**: Fallout 4 GOTY PC `1.10.163.0` (`Fallout4.exe`, `65,319,936` B, SHA-256 `5B2A58004F1856E51235132AB304B20C1434017067703E4282E8B0D5BC539623`).
- **Upstream source pin**: `momusdigital/f4_decomp` (CC0-1.0, local untracked clone under `vendor/f4_decomp/`).
- **Target hardware**: Nintendo Switch (Horizon OS, `aarch64-none-elf`, `libnx`, `deko3d`, ~3.2 GB app RAM pool, 4th core via NSP forwarder).
- **Nintendo Switch safety**: Launch ONLY via Title Override (hold `R` on an installed title). Always deploy via the active project's own deploy script/config; never hardcode LAN IPs.
