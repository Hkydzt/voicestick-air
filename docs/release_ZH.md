# VoiceStick 发布流程

> **Fork 发布目标（2026-12-18）**：本 fork 的 `.github/workflows/release.yml` 已移除 macOS 构建 job 和 VoiceStick C3 固件板。workflow 只通过 `workflow_dispatch` 手动运行，不再由 tag push 自动触发；固件目标为 M5Stack StickS3、MagiClick 2P5、VoiceStick SF32。Windows 客户端为手动 GitHub Release。

VoiceStick 发布由三部分组成：
- macOS 应用：由 GitHub Actions 构建、签名、公证并上传；
- StickS3 / C3 / Magiclick 2P5 / SF32 固件：由 Actions 构建并上传阿里云 OSS 与 GitHub Releases；
- Windows 应用：在 Windows 签名机本地构建/签名后，手动上传到对应 GitHub Release。

Windows 因签名证书在本机，顺序可以两种：先出 Windows 再让 Actions 发布 macOS/固件；或先发布 macOS/固件，再补 Windows。最后都要重新部署官网并验证所有更新 URL。

## 版本来源
发布前同时更新：
- `VERSION`
- `firmware/version.txt`

`VERSION` 供桌面打包与 Actions 使用；`firmware/version.txt` 是设备上报的固件版本，必须与 tag 一致，OTA 才能识别。
最低客户端版本放在 `firmware/minimum-app-versions.json`（键：macos/windows/linux；不需要则 `{}`）。

## 仅固件发布
修改 `firmware/version.txt` 并提交，推对应 tag：
- `firmware-v<version>`：全部四块板
- `firmware-m5stack_stick_s3-v<version>`
- `firmware-voicestick_c3-v<version>`
- `firmware-magiclick_2p5-v<version>`
- `firmware-voicestick_sf32-v<version>`

Actions 为每块板生成 OTA 镜像/manifest（ESP 另有 merged 镜像，SF32 为 UART 工厂 ZIP），更新 OSS 的 latest manifest，Pages 下次部署生效。

## Linux 发布
设置 `VERSION`，推 `linux-v<version>` tag；Actions 在 Debian 13 amd64 构建测试，产出 .deb 与 SHA256，并更新官网下载链接。

## 仅 macOS 发布
设置 `VERSION`，推 `macos-v<version>`；Actions 构建签名公证并发布 DMG/ZIP/appcast，随后部署官网。

## 仅 Windows 发布
设置 `VERSION`，在签名机构建并验证 MSI；提交并推 `windows-v<version>` 创建稳定 Release（标记为非 latest，避免覆盖组合下载），再跑 `deploy-website.yml` 并验证 appcast/MSI URL。

## 标准组合流程
1. 更新 `VERSION` 与 `firmware/version.txt`
2. 提交版本/工作流改动
3. 推 `main`
4. 推 tag：`git tag -a v0.2.4 -m "VoiceStick 0.2.4"`，`git push origin main`，`git push origin v0.2.4`

Actions 会产出 DMG/ZIP/signature、各板 OTA/merged 固件、校验和与 manifest，并上传 OSS 的 `<version>`/latest 路径；随后触发 Pages 部署刷新 appcast 与 manifest。

## Windows 先行
1. 设置 `VERSION`
2. 签名机构建 `scripts\build-msi.bat` → `desktop\windows\build-msi-x64\VoiceStick_<version>.msi`
3. 确认 `firmware/version.txt` 同版本
4. 提交/推 main 与 `v<version>`
5. Actions 完成后上传 MSI：
   `gh release upload v0.2.4 desktop/windows/build-msi-x64/VoiceStick_0.2.4.msi --repo 78/voicestick`
6. 重跑 `gh workflow run deploy-website.yml --repo 78/voicestick --ref main`

## macOS/固件先行
同上先推 main/tag，等 Actions 发布 macOS/固件；之后再构建/签名 MSI 并上传到同一 Release，重跑官网部署。MSI 上传前 Windows 客户端在 appcast 看不到新版本。

## 验证
稳定地址：
- `https://78.github.io/voicestick/appcast.xml`
- `https://78.github.io/voicestick/firmwares/m5stack_stick_s3/latest/manifest.json`
- `.../voicestick_c3/latest/manifest.json`
- `.../magiclick_2p5/latest/manifest.json`

每次发布检查 appcast、各板 manifest、OTA 与 merged URL、SF32 工厂 ZIP。