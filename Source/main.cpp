#include <Windows.h>

#include <d3d12.h>
#include <d3dcompiler.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <array>
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string>

using Microsoft::WRL::ComPtr;

namespace
{
    constexpr UINT FrameCount = 2;
    constexpr UINT WindowWidth = 1280;
    constexpr UINT WindowHeight = 720;

    void CheckHR(HRESULT HResult, const char* Message)
    {
        if (SUCCEEDED(HResult))
        {
            return;
        }

        char Buffer[256] = {};
        std::snprintf(Buffer, sizeof(Buffer), "%s (hr=0x%08X)", Message, static_cast<unsigned int>(HResult));
        throw std::runtime_error(Buffer);
    }

    std::filesystem::path GetExecutableDirectory()
    {
        wchar_t Path[MAX_PATH] = {};
        const DWORD Length = GetModuleFileNameW(nullptr, Path, static_cast<DWORD>(std::size(Path)));
        if (Length == 0 || Length == std::size(Path))
        {
            throw std::runtime_error("Failed to query executable path.");
        }

        return std::filesystem::path(std::wstring(Path, Length)).parent_path();
    }

    std::filesystem::path GetProjectRootPath()
    {
        const std::filesystem::path ExeDir = GetExecutableDirectory();
        const std::filesystem::path ProjectRoot = ExeDir.parent_path().parent_path();
        if (ProjectRoot.empty())
        {
            throw std::runtime_error("Failed to infer project root path.");
        }

        return ProjectRoot;
    }

    std::wstring GetShaderPath()
    {
        return (GetProjectRootPath() / "Source" / "Shaders" / "triangle.hlsl").wstring();
    }

    std::wstring GetLogPath()
    {
        const std::filesystem::path LogDirectory = GetProjectRootPath() / "Saved" / "Log";
        std::filesystem::create_directories(LogDirectory);
        return (LogDirectory / "triangle.log").wstring();
    }

    void ResetLog()
    {
        FILE* file = nullptr;
        if (_wfopen_s(&file, GetLogPath().c_str(), L"w") == 0 && file != nullptr)
        {
            std::fclose(file);
        }
    }

    void AppendLogLine(const char* Message)
    {
        FILE* file = nullptr;
        if (_wfopen_s(&file, GetLogPath().c_str(), L"a") != 0 || file == nullptr)
        {
            return;
        }

        std::fputs(Message, file);
        std::fputc('\n', file);
        std::fclose(file);
    }

    void EnableDebugLayer()
    {
#if defined(_DEBUG)
        ComPtr<ID3D12Debug> debugController;
        if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debugController))))
        {
            debugController->EnableDebugLayer();
        }
#endif
    }

    D3D12_RASTERIZER_DESC MakeRasterizerDesc()
    {
        D3D12_RASTERIZER_DESC Desc = {};
        Desc.FillMode = D3D12_FILL_MODE_SOLID;
        Desc.CullMode = D3D12_CULL_MODE_BACK;
        Desc.FrontCounterClockwise = FALSE;
        Desc.DepthBias = D3D12_DEFAULT_DEPTH_BIAS;
        Desc.DepthBiasClamp = D3D12_DEFAULT_DEPTH_BIAS_CLAMP;
        Desc.SlopeScaledDepthBias = D3D12_DEFAULT_SLOPE_SCALED_DEPTH_BIAS;
        Desc.DepthClipEnable = TRUE;
        Desc.MultisampleEnable = FALSE;
        Desc.AntialiasedLineEnable = FALSE;
        Desc.ForcedSampleCount = 0;
        Desc.ConservativeRaster = D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF;
        return Desc;
    }

    D3D12_BLEND_DESC MakeBlendDesc()
    {
        D3D12_BLEND_DESC Desc = {};
        Desc.AlphaToCoverageEnable = FALSE;
        Desc.IndependentBlendEnable = FALSE;

        D3D12_RENDER_TARGET_BLEND_DESC RenderTargetBlend = {};
        RenderTargetBlend.BlendEnable = FALSE;
        RenderTargetBlend.LogicOpEnable = FALSE;
        RenderTargetBlend.SrcBlend = D3D12_BLEND_ONE;
        RenderTargetBlend.DestBlend = D3D12_BLEND_ZERO;
        RenderTargetBlend.BlendOp = D3D12_BLEND_OP_ADD;
        RenderTargetBlend.SrcBlendAlpha = D3D12_BLEND_ONE;
        RenderTargetBlend.DestBlendAlpha = D3D12_BLEND_ZERO;
        RenderTargetBlend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        RenderTargetBlend.LogicOp = D3D12_LOGIC_OP_NOOP;
        RenderTargetBlend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;

        for (auto& Target : Desc.RenderTarget)
        {
            Target = RenderTargetBlend;
        }

        return Desc;
    }

    D3D12_DEPTH_STENCIL_DESC MakeDepthStencilDesc()
    {
        D3D12_DEPTH_STENCIL_DESC Desc = {};
        Desc.DepthEnable = FALSE;
        Desc.StencilEnable = FALSE;
        Desc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        Desc.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
        Desc.StencilReadMask = D3D12_DEFAULT_STENCIL_READ_MASK;
        Desc.StencilWriteMask = D3D12_DEFAULT_STENCIL_WRITE_MASK;
        Desc.FrontFace.StencilFunc = D3D12_COMPARISON_FUNC_ALWAYS;
        Desc.FrontFace.StencilPassOp = D3D12_STENCIL_OP_KEEP;
        Desc.FrontFace.StencilFailOp = D3D12_STENCIL_OP_KEEP;
        Desc.FrontFace.StencilDepthFailOp = D3D12_STENCIL_OP_KEEP;
        Desc.BackFace = Desc.FrontFace;
        return Desc;
    }

    ComPtr<IDXGIAdapter1> FindHardwareAdapter(IDXGIFactory6* Factory)
    {
        SIZE_T BestVideoMemory = 0;
        ComPtr<IDXGIAdapter1> BestAdapter;

        for (UINT Index = 0;; ++Index)
        {
            ComPtr<IDXGIAdapter1> Adapter;
            if (Factory->EnumAdapterByGpuPreference(
                    Index,
                    DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
                    IID_PPV_ARGS(&Adapter)) == DXGI_ERROR_NOT_FOUND)
            {
                break;
            }

            DXGI_ADAPTER_DESC1 Desc = {};
            Adapter->GetDesc1(&Desc);
            if ((Desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0)
            {
                continue;
            }

            ComPtr<ID3D12Device> TestDevice;
            if (FAILED(D3D12CreateDevice(Adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&TestDevice))))
            {
                continue;
            }

            if (Desc.DedicatedVideoMemory >= BestVideoMemory)
            {
                BestVideoMemory = Desc.DedicatedVideoMemory;
                BestAdapter = Adapter;
            }
        }

        return BestAdapter;
    }

    LRESULT CALLBACK WindowProc(HWND Hwnd, UINT Message, WPARAM WParam, LPARAM LParam)
    {
        switch (Message)
        {
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(Hwnd, Message, WParam, LParam);
        }
    }

    class TriangleApp
    {
    public:
        explicit TriangleApp(HINSTANCE Instance)
            : Instance_(Instance)
        {
        }

        ~TriangleApp()
        {
            if (FenceEvent_ != nullptr)
            {
                if (Device_)
                {
                    WaitForGPU();
                }
                CloseHandle(FenceEvent_);
            }
        }

        int Run(int ShowCommand)
        {
            AppendLogLine("Run started.");
            InitWindow(ShowCommand);
            AppendLogLine("Window initialized.");
            LoadPipeline();
            AppendLogLine("Pipeline initialized.");
            LoadAssets();
            AppendLogLine("Assets initialized.");

            MSG Message = {};
            while (Message.message != WM_QUIT)
            {
                if (PeekMessageW(&Message, nullptr, 0, 0, PM_REMOVE))
                {
                    TranslateMessage(&Message);
                    DispatchMessageW(&Message);
                    continue;
                }

                Render();
            }

            return static_cast<int>(Message.wParam);
        }

    private:
        void InitWindow(int ShowCommand)
        {
            const wchar_t* ClassName = L"DX12TriangleWindow";

            WNDCLASSEXW WindowClass = {};
            WindowClass.cbSize = sizeof(WindowClass);
            WindowClass.style = CS_HREDRAW | CS_VREDRAW;
            WindowClass.lpfnWndProc = WindowProc;
            WindowClass.hInstance = Instance_;
            WindowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            WindowClass.lpszClassName = ClassName;

            RegisterClassExW(&WindowClass);

            RECT Rect = {0, 0, static_cast<LONG>(WindowWidth), static_cast<LONG>(WindowHeight)};
            AdjustWindowRect(&Rect, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE);

            Hwnd_ = CreateWindowExW(
                0,
                ClassName,
                L"DX12 Triangle",
                WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                CW_USEDEFAULT,
                CW_USEDEFAULT,
                Rect.right - Rect.left,
                Rect.bottom - Rect.top,
                nullptr,
                nullptr,
                Instance_,
                nullptr);

            if (Hwnd_ == nullptr)
            {
                throw std::runtime_error("Failed to create application window.");
            }

            ShowWindow(Hwnd_, ShowCommand);
            UpdateWindow(Hwnd_);
        }

        void LoadPipeline()
        {
            EnableDebugLayer();

            UINT FactoryFlags = 0;
#if defined(_DEBUG)
            FactoryFlags |= DXGI_CREATE_FACTORY_DEBUG;
#endif
            CheckHR(CreateDXGIFactory2(FactoryFlags, IID_PPV_ARGS(&Factory_)), "Failed to create DXGI factory.");

            ComPtr<IDXGIFactory6> Factory6;
            CheckHR(Factory_.As(&Factory6), "Failed to query IDXGIFactory6.");

            ComPtr<IDXGIAdapter1> Adapter = FindHardwareAdapter(Factory6.Get());
            if (!Adapter)
            {
                CheckHR(Factory_->EnumWarpAdapter(IID_PPV_ARGS(&Adapter)), "Failed to find a DX12-capable adapter.");
            }

            CheckHR(D3D12CreateDevice(Adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&Device_)), "Failed to create D3D12 device.");

            D3D12_COMMAND_QUEUE_DESC QueueDesc = {};
            QueueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
            QueueDesc.Priority = D3D12_COMMAND_QUEUE_PRIORITY_NORMAL;
            QueueDesc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
            QueueDesc.NodeMask = 0;
            CheckHR(Device_->CreateCommandQueue(&QueueDesc, IID_PPV_ARGS(&CommandQueue_)), "Failed to create command queue.");

            DXGI_SWAP_CHAIN_DESC1 SwapChainDesc = {};
            SwapChainDesc.BufferCount = FrameCount;
            SwapChainDesc.Width = WindowWidth;
            SwapChainDesc.Height = WindowHeight;
            SwapChainDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            SwapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            SwapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
            SwapChainDesc.SampleDesc.Count = 1;

            ComPtr<IDXGISwapChain1> SwapChain1;
            CheckHR(
                Factory_->CreateSwapChainForHwnd(CommandQueue_.Get(), Hwnd_, &SwapChainDesc, nullptr, nullptr, &SwapChain1),
                "Failed to create swap chain.");
            CheckHR(Factory_->MakeWindowAssociation(Hwnd_, DXGI_MWA_NO_ALT_ENTER), "Failed to configure window association.");
            CheckHR(SwapChain1.As(&SwapChain_), "Failed to query IDXGISwapChain3.");
            FrameIndex_ = SwapChain_->GetCurrentBackBufferIndex();

            D3D12_DESCRIPTOR_HEAP_DESC RTVHeapDesc = {};
            RTVHeapDesc.NumDescriptors = FrameCount;
            RTVHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
            RTVHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
            CheckHR(Device_->CreateDescriptorHeap(&RTVHeapDesc, IID_PPV_ARGS(&RTVHeap_)), "Failed to create RTV heap.");
            RTVDescriptorSize_ = Device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

            D3D12_CPU_DESCRIPTOR_HANDLE RTVHandle = RTVHeap_->GetCPUDescriptorHandleForHeapStart();
            for (UINT Index = 0; Index < FrameCount; ++Index)
            {
                CheckHR(SwapChain_->GetBuffer(Index, IID_PPV_ARGS(&RenderTargets_[Index])), "Failed to retrieve back buffer.");
                Device_->CreateRenderTargetView(RenderTargets_[Index].Get(), nullptr, RTVHandle);
                RTVHandle.ptr += static_cast<SIZE_T>(RTVDescriptorSize_);

                CheckHR(
                    Device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&CommandAllocators_[Index])),
                    "Failed to create command allocator.");
            }
        }

        void LoadAssets()
        {
            D3D12_ROOT_SIGNATURE_DESC RootSignatureDesc = {};
            RootSignatureDesc.NumParameters = 0;
            RootSignatureDesc.pParameters = nullptr;
            RootSignatureDesc.NumStaticSamplers = 0;
            RootSignatureDesc.pStaticSamplers = nullptr;
            RootSignatureDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

            ComPtr<ID3DBlob> SerializedRootSignature;
            ComPtr<ID3DBlob> RootSignatureError;
            CheckHR(
                D3D12SerializeRootSignature(
                    &RootSignatureDesc,
                    D3D_ROOT_SIGNATURE_VERSION_1,
                    &SerializedRootSignature,
                    &RootSignatureError),
                "Failed to serialize root signature.");
            CheckHR(
                Device_->CreateRootSignature(
                    0,
                    SerializedRootSignature->GetBufferPointer(),
                    SerializedRootSignature->GetBufferSize(),
                    IID_PPV_ARGS(&RootSignature_)),
                "Failed to create root signature.");

            constexpr UINT CompileFlags =
#if defined(_DEBUG)
                D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#else
                0;
#endif

            ComPtr<ID3DBlob> VertexShader;
            ComPtr<ID3DBlob> PixelShader;
            ComPtr<ID3DBlob> ShaderError;

            const std::wstring ShaderPath = GetShaderPath();
            CheckHR(
                D3DCompileFromFile(
                    ShaderPath.c_str(),
                    nullptr,
                    D3D_COMPILE_STANDARD_FILE_INCLUDE,
                    "VSMain",
                    "vs_5_0",
                    CompileFlags,
                    0,
                    &VertexShader,
                    &ShaderError),
                "Failed to compile vertex shader.");

            ShaderError.Reset();
            CheckHR(
                D3DCompileFromFile(
                    ShaderPath.c_str(),
                    nullptr,
                    D3D_COMPILE_STANDARD_FILE_INCLUDE,
                    "PSMain",
                    "ps_5_0",
                    CompileFlags,
                    0,
                    &PixelShader,
                    &ShaderError),
                "Failed to compile pixel shader.");

            D3D12_INPUT_LAYOUT_DESC InputLayout = {};

            D3D12_GRAPHICS_PIPELINE_STATE_DESC PipelineStateDesc = {};
            PipelineStateDesc.pRootSignature = RootSignature_.Get();
            PipelineStateDesc.VS = {VertexShader->GetBufferPointer(), VertexShader->GetBufferSize()};
            PipelineStateDesc.PS = {PixelShader->GetBufferPointer(), PixelShader->GetBufferSize()};
            PipelineStateDesc.BlendState = MakeBlendDesc();
            PipelineStateDesc.SampleMask = UINT_MAX;
            PipelineStateDesc.RasterizerState = MakeRasterizerDesc();
            PipelineStateDesc.DepthStencilState = MakeDepthStencilDesc();
            PipelineStateDesc.InputLayout = InputLayout;
            PipelineStateDesc.IBStripCutValue = D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_DISABLED;
            PipelineStateDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
            PipelineStateDesc.NumRenderTargets = 1;
            PipelineStateDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
            PipelineStateDesc.DSVFormat = DXGI_FORMAT_UNKNOWN;
            PipelineStateDesc.SampleDesc.Count = 1;
            CheckHR(Device_->CreateGraphicsPipelineState(&PipelineStateDesc, IID_PPV_ARGS(&PipelineState_)), "Failed to create PSO.");

            CheckHR(
                Device_->CreateCommandList(
                    0,
                    D3D12_COMMAND_LIST_TYPE_DIRECT,
                    CommandAllocators_[FrameIndex_].Get(),
                    PipelineState_.Get(),
                    IID_PPV_ARGS(&CommandList_)),
                "Failed to create command list.");
            CheckHR(CommandList_->Close(), "Failed to close initial command list.");

            Viewport_.TopLeftX = 0.0f;
            Viewport_.TopLeftY = 0.0f;
            Viewport_.Width = static_cast<float>(WindowWidth);
            Viewport_.Height = static_cast<float>(WindowHeight);
            Viewport_.MinDepth = 0.0f;
            Viewport_.MaxDepth = 1.0f;

            ScissorRect_.left = 0;
            ScissorRect_.top = 0;
            ScissorRect_.right = static_cast<LONG>(WindowWidth);
            ScissorRect_.bottom = static_cast<LONG>(WindowHeight);

            CheckHR(Device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&Fence_)), "Failed to create fence.");
            FenceValues_[FrameIndex_] = 1;
            FenceEvent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
            if (FenceEvent_ == nullptr)
            {
                throw std::runtime_error("Failed to create fence event.");
            }
        }

        void PopulateCommandList()
        {
            CheckHR(CommandAllocators_[FrameIndex_]->Reset(), "Failed to reset command allocator.");
            CheckHR(CommandList_->Reset(CommandAllocators_[FrameIndex_].Get(), PipelineState_.Get()), "Failed to reset command list.");

            CommandList_->SetGraphicsRootSignature(RootSignature_.Get());
            CommandList_->RSSetViewports(1, &Viewport_);
            CommandList_->RSSetScissorRects(1, &ScissorRect_);

            D3D12_RESOURCE_BARRIER ToRenderTarget = {};
            ToRenderTarget.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            ToRenderTarget.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
            ToRenderTarget.Transition.pResource = RenderTargets_[FrameIndex_].Get();
            ToRenderTarget.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
            ToRenderTarget.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
            ToRenderTarget.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            CommandList_->ResourceBarrier(1, &ToRenderTarget);

            D3D12_CPU_DESCRIPTOR_HANDLE RTVHandle = RTVHeap_->GetCPUDescriptorHandleForHeapStart();
            RTVHandle.ptr += static_cast<SIZE_T>(FrameIndex_) * static_cast<SIZE_T>(RTVDescriptorSize_);

            constexpr float ClearColor[] = {0.08f, 0.12f, 0.18f, 1.0f};
            CommandList_->OMSetRenderTargets(1, &RTVHandle, FALSE, nullptr);
            CommandList_->ClearRenderTargetView(RTVHandle, ClearColor, 0, nullptr);
            CommandList_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            CommandList_->DrawInstanced(3, 1, 0, 0);

            D3D12_RESOURCE_BARRIER ToPresent = ToRenderTarget;
            ToPresent.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
            ToPresent.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
            CommandList_->ResourceBarrier(1, &ToPresent);

            CheckHR(CommandList_->Close(), "Failed to close command list.");
        }

        void Render()
        {
            PopulateCommandList();

            ID3D12CommandList* CommandLists[] = {CommandList_.Get()};
            CommandQueue_->ExecuteCommandLists(1, CommandLists);

            CheckHR(SwapChain_->Present(1, 0), "Failed to present swap chain.");
            if (!HasLoggedFirstFrame_)
            {
                AppendLogLine("First frame presented.");
                HasLoggedFirstFrame_ = true;
            }
            MoveToNextFrame();
        }

        void WaitForGPU()
        {
            const UINT64 FenceValue = FenceValues_[FrameIndex_];
            CheckHR(CommandQueue_->Signal(Fence_.Get(), FenceValue), "Failed to signal fence.");
            CheckHR(Fence_->SetEventOnCompletion(FenceValue, FenceEvent_), "Failed to wait for GPU.");
            WaitForSingleObject(FenceEvent_, INFINITE);
            FenceValues_[FrameIndex_]++;
        }

        void MoveToNextFrame()
        {
            const UINT64 CurrentFenceValue = FenceValues_[FrameIndex_];
            CheckHR(CommandQueue_->Signal(Fence_.Get(), CurrentFenceValue), "Failed to advance fence.");

            FrameIndex_ = SwapChain_->GetCurrentBackBufferIndex();
            if (Fence_->GetCompletedValue() < FenceValues_[FrameIndex_])
            {
                CheckHR(Fence_->SetEventOnCompletion(FenceValues_[FrameIndex_], FenceEvent_), "Failed to wait for frame fence.");
                WaitForSingleObject(FenceEvent_, INFINITE);
            }

            FenceValues_[FrameIndex_] = CurrentFenceValue + 1;
        }

        HINSTANCE Instance_ = nullptr;
        HWND Hwnd_ = nullptr;

        ComPtr<IDXGIFactory4> Factory_;
        ComPtr<ID3D12Device> Device_;
        ComPtr<ID3D12CommandQueue> CommandQueue_;
        ComPtr<IDXGISwapChain3> SwapChain_;
        ComPtr<ID3D12DescriptorHeap> RTVHeap_;
        std::array<ComPtr<ID3D12Resource>, FrameCount> RenderTargets_;
        std::array<ComPtr<ID3D12CommandAllocator>, FrameCount> CommandAllocators_;
        ComPtr<ID3D12GraphicsCommandList> CommandList_;
        ComPtr<ID3D12RootSignature> RootSignature_;
        ComPtr<ID3D12PipelineState> PipelineState_;
        ComPtr<ID3D12Fence> Fence_;

        UINT RTVDescriptorSize_ = 0;
        UINT FrameIndex_ = 0;
        std::array<UINT64, FrameCount> FenceValues_ = {};
        HANDLE FenceEvent_ = nullptr;
        D3D12_VIEWPORT Viewport_ = {};
        D3D12_RECT ScissorRect_ = {};
        bool HasLoggedFirstFrame_ = false;
    };
} // namespace

int WINAPI wWinMain(HINSTANCE Instance, HINSTANCE, PWSTR, int ShowCommand)
{
    ResetLog();
    AppendLogLine("Application entry.");

    try
    {
        TriangleApp App(Instance);
        return App.Run(ShowCommand);
    }
    catch (const std::exception& Exception)
    {
        AppendLogLine(Exception.what());
        MessageBoxA(nullptr, Exception.what(), "DX12 Triangle Error", MB_OK | MB_ICONERROR);
        return -1;
    }
}
