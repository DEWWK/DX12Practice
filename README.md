# DX12 Triangle

这是一个从零搭建的最小 DirectX 12 三角形示例。

工程内容：

- `DX12Triangle.sln` / `DX12Triangle.vcxproj`：Rider / Visual Studio 直接打开和构建的工程文件
- `Source/main.cpp`：Win32 窗口、DXGI 交换链、D3D12 设备、命令队列、PSO 和渲染循环
- `Source/Shaders/triangle.hlsl`：使用 `SV_VertexID` 直接生成三角形顶点和颜色

## 构建

### Rider

1. 用 Rider 打开仓库根目录下的 `DX12Triangle.sln`
2. 选择 `Debug | x64` 或 `Release | x64`
3. 直接执行 Build / Run / Debug

成功后会生成：

```text
bin\Debug\DX12Triangle.exe
```

### 环境要求

需要本机安装：

- Visual Studio 2022 C++ Build Tools
- MSVC `v143` 工具链
- Windows 10 / 11 SDK

## 运行

如果当前配置是 `Debug | x64`，可执行文件位于：

```text
bin\Debug\DX12Triangle.exe
```

程序运行时会直接读取仓库里的 Shader 源文件：

```text
Source\Shaders\triangle.hlsl
```

日志会写到：

```text
Saved\Log\triangle.log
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
