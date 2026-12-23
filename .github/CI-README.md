# CI/CD 配置说明

本项目同时支持两套 CI：

## GitHub Actions（自动构建）

- 流水线：`.github/workflows/release.yml`
- 触发方式：
  - 推送 `v*` 标签（如 `git tag v1.0.0 && git push origin v1.0.0`）
  - 手动运行（Actions 页面 → Run workflow），可指定版本号、是否发布、macOS 架构
- 三个构建任务：Linux x86_64（Ubuntu 22.04）、Windows x86_64（windows-2022）、macOS（macos-14，arm64/x86_64/universal 可选）
- 三端构建完成后，release 任务自动创建 GitHub Release 草稿并上传产物

### 使用步骤

1. 将仓库推送到 GitHub（SnapCove 当前远程为 Gitee，需添加 GitHub 远程）
2. 在 GitHub 上给仓库配置 Secrets（可选）：
   - `SNAPCOVE_CODESIGN_IDENTITY`：macOS 签名身份（默认 ad-hoc）
   - `SNAPCOVE_NOTARY_PROFILE`：macOS 公证 keychain 配置
3. 推送标签或手动运行即可

## Gitee Go（自建流水线）

- 流水线：`.workflow/release-linux.yml`（Linux 云端构建 + Gitee 发行版上传）
- Windows / macOS 示例：`.workflow/release-windows.yml.example` / `.workflow/release-macos.yml.example`（需自托管主机组）
- 触发方式：推送 `v*` 标签

### 使用步骤

1. 在 Gitee Go 控制台创建流水线，选择仓库后发布配置
2. 配置保密变量（控制台「流水线变量」）：
   - `GITEE_TOKEN`：Gitee 私人令牌（需 projects 权限）
   - `GITEE_REPO`：仓库名（如 `snapcove/SnapCove`）
3. 推送 `v*` 标签即触发构建，产物自动上传到 Gitee 发行版

### 共享脚本

- `scripts/ci/ci-linux.sh`：Linux 依赖 + Qt 安装 + 构建打包（GitHub Actions / Gitee Go 通用）
- `scripts/ci/ci-macos.sh`：macOS 构建打包（macos-14）
- `scripts/ci/ci-windows.ps1`：Windows 构建打包（windows-2022）
- `scripts/ci/gitee-release.sh`：上传产物到 Gitee 发行版（未配置 Token 时静默跳过）
