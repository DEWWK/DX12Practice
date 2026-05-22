# DX12 Triangle

这是一个从零搭建的最小 DirectX 12 三角形示例。

工程内容：

- `src/main.cpp`：Win32 窗口、DXGI 交换链、D3D12 设备、命令队列、PSO 和渲染循环
- `shaders/triangle.hlsl`：使用 `SV_VertexID` 直接生成三角形顶点和颜色
- `CMakeLists.txt` / `CMakePresets.json`：推荐的 CMake 构建入口，适合 VS Code 的 CMake Tools

## 构建

### 推荐：使用 CMake

命令行方式：

```powershell
cmake --preset vs2022-x64
cmake --build --preset debug
```

成功后会生成：

```text
bin\Debug\DX12Triangle.exe
bin\Debug\triangle.hlsl
```

### VS Code

仓库里已经带了 `CMakePresets.json` 和 `.vscode/settings.json`，打开项目后 CMake Tools 应该会直接识别 `vs2022-x64` 预设，不再要求你先手动选择 Toolkit / Kit。

如果侧边栏还没刷新出来，可以执行一次：

```text
CMake: Select Configure Preset
```

然后选择：

```text
Visual Studio 2022 x64
```

之后直接配置、构建、调试即可。

## 运行

如果你走的是 CMake `Debug` 预设，直接启动：

```powershell
.\bin\Debug\DX12Triangle.exe
```

程序启动后会在可执行文件旁边写一份日志：

```text
bin\Debug\triangle.log
```

## 说明

这个示例为了先把 DX12 渲染管线跑通，故意做得很小：

- 不创建顶点缓冲
- 顶点位置和颜色在 HLSL 里通过 `SV_VertexID` 生成
- 只渲染一个彩色三角形
- 使用双缓冲和 fence 做基础同步

后续如果你愿意，我们可以继续往这个工程里加：

- 顶点缓冲和索引缓冲
- 常量缓冲和变换矩阵
- 深度缓冲
- 纹理采样
- ImGui 或简单相机控制
