#include <windows.h>

#include <d3d12.h>
#include <d3dcompiler.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <array>
#include <cstdio>
#include <stdexcept>
#include <string>

using Microsoft::WRL::ComPtr;

namespace
{
constexpr UINT kFrameCount = 2;
constexpr UINT kWindowWidth = 1280;
constexpr UINT kWindowHeight = 720;

void CheckHr(HRESULT hr, const char* message)
{
    if (SUCCEEDED(hr))
    {
        return;
    }

    char buffer[256] = {};
    std::snprintf(buffer, sizeof(buffer), "%s (hr=0x%08X)", message, static_cast<unsigned int>(hr));
    throw std::runtime_error(buffer);
}

std::wstring GetExecutableDirectory()
{
    wchar_t path[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameW(nullptr, path, static_cast<DWORD>(std::size(path)));
    if (length == 0 || length == std::size(path))
    {
        throw std::runtime_error("Failed to query executable path.");
    }

    std::wstring exePath(path, length);
    const size_t slash = exePath.find_last_of(L"\\/");
    if (slash == std::wstring::npos)
    {
        return L".";
    }

    return exePath.substr(0, slash);
}

std::wstring GetShaderPath()
{
    return GetExecutableDirectory() + L"\\triangle.hlsl";
}

std::wstring GetLogPath()
{
    return GetExecutableDirectory() + L"\\triangle.log";
}

void ResetLog()
{
    FILE* file = nullptr;
    if (_wfopen_s(&file, GetLogPath().c_str(), L"w") == 0 && file != nullptr)
    {
        std::fclose(file);
    }
}

void AppendLogLine(const char* message)
{
    FILE* file = nullptr;
    if (_wfopen_s(&file, GetLogPath().c_str(), L"a") != 0 || file == nullptr)
    {
        return;
    }

    std::fputs(message, file);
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
    D3D12_RASTERIZER_DESC desc = {};
    desc.FillMode = D3D12_FILL_MODE_SOLID;
    desc.CullMode = D3D12_CULL_MODE_BACK;
    desc.FrontCounterClockwise = FALSE;
    desc.DepthBias = D3D12_DEFAULT_DEPTH_BIAS;
    desc.DepthBiasClamp = D3D12_DEFAULT_DEPTH_BIAS_CLAMP;
    desc.SlopeScaledDepthBias = D3D12_DEFAULT_SLOPE_SCALED_DEPTH_BIAS;
    desc.DepthClipEnable = TRUE;
    desc.MultisampleEnable = FALSE;
    desc.AntialiasedLineEnable = FALSE;
    desc.ForcedSampleCount = 0;
    desc.ConservativeRaster = D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF;
    return desc;
}

D3D12_BLEND_DESC MakeBlendDesc()
{
    D3D12_BLEND_DESC desc = {};
    desc.AlphaToCoverageEnable = FALSE;
    desc.IndependentBlendEnable = FALSE;

    D3D12_RENDER_TARGET_BLEND_DESC renderTargetBlend = {};
    renderTargetBlend.BlendEnable = FALSE;
    renderTargetBlend.LogicOpEnable = FALSE;
    renderTargetBlend.SrcBlend = D3D12_BLEND_ONE;
    renderTargetBlend.DestBlend = D3D12_BLEND_ZERO;
    renderTargetBlend.BlendOp = D3D12_BLEND_OP_ADD;
    renderTargetBlend.SrcBlendAlpha = D3D12_BLEND_ONE;
    renderTargetBlend.DestBlendAlpha = D3D12_BLEND_ZERO;
    renderTargetBlend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    renderTargetBlend.LogicOp = D3D12_LOGIC_OP_NOOP;
    renderTargetBlend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;

    for (auto& target : desc.RenderTarget)
    {
        target = renderTargetBlend;
    }

    return desc;
}

D3D12_DEPTH_STENCIL_DESC MakeDepthStencilDesc()
{
    D3D12_DEPTH_STENCIL_DESC desc = {};
    desc.DepthEnable = FALSE;
    desc.StencilEnable = FALSE;
    desc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
    desc.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
    desc.StencilReadMask = D3D12_DEFAULT_STENCIL_READ_MASK;
    desc.StencilWriteMask = D3D12_DEFAULT_STENCIL_WRITE_MASK;
    desc.FrontFace.StencilFunc = D3D12_COMPARISON_FUNC_ALWAYS;
    desc.FrontFace.StencilPassOp = D3D12_STENCIL_OP_KEEP;
    desc.FrontFace.StencilFailOp = D3D12_STENCIL_OP_KEEP;
    desc.FrontFace.StencilDepthFailOp = D3D12_STENCIL_OP_KEEP;
    desc.BackFace = desc.FrontFace;
    return desc;
}

ComPtr<IDXGIAdapter1> FindHardwareAdapter(IDXGIFactory6* factory)
{
    SIZE_T bestVideoMemory = 0;
    ComPtr<IDXGIAdapter1> bestAdapter;

    for (UINT index = 0;; ++index)
    {
        ComPtr<IDXGIAdapter1> adapter;
        if (factory->EnumAdapterByGpuPreference(
                index,
                DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
                IID_PPV_ARGS(&adapter)) == DXGI_ERROR_NOT_FOUND)
        {
            break;
        }

        DXGI_ADAPTER_DESC1 desc = {};
        adapter->GetDesc1(&desc);
        if ((desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0)
        {
            continue;
        }

        ComPtr<ID3D12Device> testDevice;
        if (FAILED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&testDevice))))
        {
            continue;
        }

        if (desc.DedicatedVideoMemory >= bestVideoMemory)
        {
            bestVideoMemory = desc.DedicatedVideoMemory;
            bestAdapter = adapter;
        }
    }

    return bestAdapter;
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
}

class TriangleApp
{
public:
    explicit TriangleApp(HINSTANCE instance)
        : instance_(instance)
    {
    }

    ~TriangleApp()
    {
        if (fenceEvent_ != nullptr)
        {
            if (device_)
            {
                WaitForGpu();
            }
            CloseHandle(fenceEvent_);
        }
    }

    int Run(int showCommand)
    {
        AppendLogLine("Run started.");
        InitWindow(showCommand);
        AppendLogLine("Window initialized.");
        LoadPipeline();
        AppendLogLine("Pipeline initialized.");
        LoadAssets();
        AppendLogLine("Assets initialized.");

        MSG message = {};
        while (message.message != WM_QUIT)
        {
            if (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
            {
                TranslateMessage(&message);
                DispatchMessageW(&message);
                continue;
            }

            Render();
        }

        return static_cast<int>(message.wParam);
    }

private:
    void InitWindow(int showCommand)
    {
        const wchar_t* className = L"DX12TriangleWindow";

        WNDCLASSEXW windowClass = {};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.style = CS_HREDRAW | CS_VREDRAW;
        windowClass.lpfnWndProc = WindowProc;
        windowClass.hInstance = instance_;
        windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        windowClass.lpszClassName = className;

        RegisterClassExW(&windowClass);

        RECT rect = {0, 0, static_cast<LONG>(kWindowWidth), static_cast<LONG>(kWindowHeight)};
        AdjustWindowRect(&rect, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE);

        hwnd_ = CreateWindowExW(
            0,
            className,
            L"DX12 Triangle",
            WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
            CW_USEDEFAULT,
            CW_USEDEFAULT,
            rect.right - rect.left,
            rect.bottom - rect.top,
            nullptr,
            nullptr,
            instance_,
            nullptr);

        if (hwnd_ == nullptr)
        {
            throw std::runtime_error("Failed to create application window.");
        }

        ShowWindow(hwnd_, showCommand);
        UpdateWindow(hwnd_);
    }

    void LoadPipeline()
    {
        EnableDebugLayer();

        UINT factoryFlags = 0;
#if defined(_DEBUG)
        factoryFlags |= DXGI_CREATE_FACTORY_DEBUG;
#endif
        CheckHr(CreateDXGIFactory2(factoryFlags, IID_PPV_ARGS(&factory_)), "Failed to create DXGI factory.");

        ComPtr<IDXGIFactory6> factory6;
        CheckHr(factory_.As(&factory6), "Failed to query IDXGIFactory6.");

        ComPtr<IDXGIAdapter1> adapter = FindHardwareAdapter(factory6.Get());
        if (!adapter)
        {
            CheckHr(factory_->EnumWarpAdapter(IID_PPV_ARGS(&adapter)), "Failed to find a DX12-capable adapter.");
        }

        CheckHr(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device_)), "Failed to create D3D12 device.");

        D3D12_COMMAND_QUEUE_DESC queueDesc = {};
        queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        queueDesc.Priority = D3D12_COMMAND_QUEUE_PRIORITY_NORMAL;
        queueDesc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
        queueDesc.NodeMask = 0;
        CheckHr(device_->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&commandQueue_)), "Failed to create command queue.");

        DXGI_SWAP_CHAIN_DESC1 swapChainDesc = {};
        swapChainDesc.BufferCount = kFrameCount;
        swapChainDesc.Width = kWindowWidth;
        swapChainDesc.Height = kWindowHeight;
        swapChainDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        swapChainDesc.SampleDesc.Count = 1;

        ComPtr<IDXGISwapChain1> swapChain1;
        CheckHr(
            factory_->CreateSwapChainForHwnd(commandQueue_.Get(), hwnd_, &swapChainDesc, nullptr, nullptr, &swapChain1),
            "Failed to create swap chain.");
        CheckHr(factory_->MakeWindowAssociation(hwnd_, DXGI_MWA_NO_ALT_ENTER), "Failed to configure window association.");
        CheckHr(swapChain1.As(&swapChain_), "Failed to query IDXGISwapChain3.");
        frameIndex_ = swapChain_->GetCurrentBackBufferIndex();

        D3D12_DESCRIPTOR_HEAP_DESC rtvHeapDesc = {};
        rtvHeapDesc.NumDescriptors = kFrameCount;
        rtvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        rtvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
        CheckHr(device_->CreateDescriptorHeap(&rtvHeapDesc, IID_PPV_ARGS(&rtvHeap_)), "Failed to create RTV heap.");
        rtvDescriptorSize_ = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

        D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = rtvHeap_->GetCPUDescriptorHandleForHeapStart();
        for (UINT index = 0; index < kFrameCount; ++index)
        {
            CheckHr(swapChain_->GetBuffer(index, IID_PPV_ARGS(&renderTargets_[index])), "Failed to retrieve back buffer.");
            device_->CreateRenderTargetView(renderTargets_[index].Get(), nullptr, rtvHandle);
            rtvHandle.ptr += static_cast<SIZE_T>(rtvDescriptorSize_);

            CheckHr(
                device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&commandAllocators_[index])),
                "Failed to create command allocator.");
        }
    }

    void LoadAssets()
    {
        D3D12_ROOT_SIGNATURE_DESC rootSignatureDesc = {};
        rootSignatureDesc.NumParameters = 0;
        rootSignatureDesc.pParameters = nullptr;
        rootSignatureDesc.NumStaticSamplers = 0;
        rootSignatureDesc.pStaticSamplers = nullptr;
        rootSignatureDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

        ComPtr<ID3DBlob> serializedRootSignature;
        ComPtr<ID3DBlob> rootSignatureError;
        CheckHr(
            D3D12SerializeRootSignature(
                &rootSignatureDesc,
                D3D_ROOT_SIGNATURE_VERSION_1,
                &serializedRootSignature,
                &rootSignatureError),
            "Failed to serialize root signature.");
        CheckHr(
            device_->CreateRootSignature(
                0,
                serializedRootSignature->GetBufferPointer(),
                serializedRootSignature->GetBufferSize(),
                IID_PPV_ARGS(&rootSignature_)),
            "Failed to create root signature.");

        constexpr UINT compileFlags =
#if defined(_DEBUG)
            D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#else
            0;
#endif

        ComPtr<ID3DBlob> vertexShader;
        ComPtr<ID3DBlob> pixelShader;
        ComPtr<ID3DBlob> shaderError;

        const std::wstring shaderPath = GetShaderPath();
        CheckHr(
            D3DCompileFromFile(
                shaderPath.c_str(),
                nullptr,
                D3D_COMPILE_STANDARD_FILE_INCLUDE,
                "VSMain",
                "vs_5_0",
                compileFlags,
                0,
                &vertexShader,
                &shaderError),
            "Failed to compile vertex shader.");

        shaderError.Reset();
        CheckHr(
            D3DCompileFromFile(
                shaderPath.c_str(),
                nullptr,
                D3D_COMPILE_STANDARD_FILE_INCLUDE,
                "PSMain",
                "ps_5_0",
                compileFlags,
                0,
                &pixelShader,
                &shaderError),
            "Failed to compile pixel shader.");

        D3D12_INPUT_LAYOUT_DESC inputLayout = {};

        D3D12_GRAPHICS_PIPELINE_STATE_DESC pipelineStateDesc = {};
        pipelineStateDesc.pRootSignature = rootSignature_.Get();
        pipelineStateDesc.VS = {vertexShader->GetBufferPointer(), vertexShader->GetBufferSize()};
        pipelineStateDesc.PS = {pixelShader->GetBufferPointer(), pixelShader->GetBufferSize()};
        pipelineStateDesc.BlendState = MakeBlendDesc();
        pipelineStateDesc.SampleMask = UINT_MAX;
        pipelineStateDesc.RasterizerState = MakeRasterizerDesc();
        pipelineStateDesc.DepthStencilState = MakeDepthStencilDesc();
        pipelineStateDesc.InputLayout = inputLayout;
        pipelineStateDesc.IBStripCutValue = D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_DISABLED;
        pipelineStateDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        pipelineStateDesc.NumRenderTargets = 1;
        pipelineStateDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
        pipelineStateDesc.DSVFormat = DXGI_FORMAT_UNKNOWN;
        pipelineStateDesc.SampleDesc.Count = 1;
        CheckHr(device_->CreateGraphicsPipelineState(&pipelineStateDesc, IID_PPV_ARGS(&pipelineState_)), "Failed to create PSO.");

        CheckHr(
            device_->CreateCommandList(
                0,
                D3D12_COMMAND_LIST_TYPE_DIRECT,
                commandAllocators_[frameIndex_].Get(),
                pipelineState_.Get(),
                IID_PPV_ARGS(&commandList_)),
            "Failed to create command list.");
        CheckHr(commandList_->Close(), "Failed to close initial command list.");

        viewport_.TopLeftX = 0.0f;
        viewport_.TopLeftY = 0.0f;
        viewport_.Width = static_cast<float>(kWindowWidth);
        viewport_.Height = static_cast<float>(kWindowHeight);
        viewport_.MinDepth = 0.0f;
        viewport_.MaxDepth = 1.0f;

        scissorRect_.left = 0;
        scissorRect_.top = 0;
        scissorRect_.right = static_cast<LONG>(kWindowWidth);
        scissorRect_.bottom = static_cast<LONG>(kWindowHeight);

        CheckHr(device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_)), "Failed to create fence.");
        fenceValues_[frameIndex_] = 1;
        fenceEvent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (fenceEvent_ == nullptr)
        {
            throw std::runtime_error("Failed to create fence event.");
        }
    }

    void PopulateCommandList()
    {
        CheckHr(commandAllocators_[frameIndex_]->Reset(), "Failed to reset command allocator.");
        CheckHr(commandList_->Reset(commandAllocators_[frameIndex_].Get(), pipelineState_.Get()), "Failed to reset command list.");

        commandList_->SetGraphicsRootSignature(rootSignature_.Get());
        commandList_->RSSetViewports(1, &viewport_);
        commandList_->RSSetScissorRects(1, &scissorRect_);

        D3D12_RESOURCE_BARRIER toRenderTarget = {};
        toRenderTarget.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        toRenderTarget.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
        toRenderTarget.Transition.pResource = renderTargets_[frameIndex_].Get();
        toRenderTarget.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
        toRenderTarget.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        toRenderTarget.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        commandList_->ResourceBarrier(1, &toRenderTarget);

        D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = rtvHeap_->GetCPUDescriptorHandleForHeapStart();
        rtvHandle.ptr += static_cast<SIZE_T>(frameIndex_) * static_cast<SIZE_T>(rtvDescriptorSize_);

        constexpr float clearColor[] = {0.08f, 0.12f, 0.18f, 1.0f};
        commandList_->OMSetRenderTargets(1, &rtvHandle, FALSE, nullptr);
        commandList_->ClearRenderTargetView(rtvHandle, clearColor, 0, nullptr);
        commandList_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        commandList_->DrawInstanced(3, 1, 0, 0);

        D3D12_RESOURCE_BARRIER toPresent = toRenderTarget;
        toPresent.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        toPresent.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
        commandList_->ResourceBarrier(1, &toPresent);

        CheckHr(commandList_->Close(), "Failed to close command list.");
    }

    void Render()
    {
        PopulateCommandList();

        ID3D12CommandList* commandLists[] = {commandList_.Get()};
        commandQueue_->ExecuteCommandLists(1, commandLists);

        CheckHr(swapChain_->Present(1, 0), "Failed to present swap chain.");
        if (!hasLoggedFirstFrame_)
        {
            AppendLogLine("First frame presented.");
            hasLoggedFirstFrame_ = true;
        }
        MoveToNextFrame();
    }

    void WaitForGpu()
    {
        const UINT64 fenceValue = fenceValues_[frameIndex_];
        CheckHr(commandQueue_->Signal(fence_.Get(), fenceValue), "Failed to signal fence.");
        CheckHr(fence_->SetEventOnCompletion(fenceValue, fenceEvent_), "Failed to wait for GPU.");
        WaitForSingleObject(fenceEvent_, INFINITE);
        fenceValues_[frameIndex_]++;
    }

    void MoveToNextFrame()
    {
        const UINT64 currentFenceValue = fenceValues_[frameIndex_];
        CheckHr(commandQueue_->Signal(fence_.Get(), currentFenceValue), "Failed to advance fence.");

        frameIndex_ = swapChain_->GetCurrentBackBufferIndex();
        if (fence_->GetCompletedValue() < fenceValues_[frameIndex_])
        {
            CheckHr(fence_->SetEventOnCompletion(fenceValues_[frameIndex_], fenceEvent_), "Failed to wait for frame fence.");
            WaitForSingleObject(fenceEvent_, INFINITE);
        }

        fenceValues_[frameIndex_] = currentFenceValue + 1;
    }

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;

    ComPtr<IDXGIFactory4> factory_;
    ComPtr<ID3D12Device> device_;
    ComPtr<ID3D12CommandQueue> commandQueue_;
    ComPtr<IDXGISwapChain3> swapChain_;
    ComPtr<ID3D12DescriptorHeap> rtvHeap_;
    std::array<ComPtr<ID3D12Resource>, kFrameCount> renderTargets_;
    std::array<ComPtr<ID3D12CommandAllocator>, kFrameCount> commandAllocators_;
    ComPtr<ID3D12GraphicsCommandList> commandList_;
    ComPtr<ID3D12RootSignature> rootSignature_;
    ComPtr<ID3D12PipelineState> pipelineState_;
    ComPtr<ID3D12Fence> fence_;

    UINT rtvDescriptorSize_ = 0;
    UINT frameIndex_ = 0;
    std::array<UINT64, kFrameCount> fenceValues_ = {};
    HANDLE fenceEvent_ = nullptr;
    D3D12_VIEWPORT viewport_ = {};
    D3D12_RECT scissorRect_ = {};
    bool hasLoggedFirstFrame_ = false;
};
} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand)
{
    ResetLog();
    AppendLogLine("Application entry.");
    try
    {
        TriangleApp app(instance);
        return app.Run(showCommand);
    }
    catch (const std::exception& exception)
    {
        AppendLogLine(exception.what());
        MessageBoxA(nullptr, exception.what(), "DX12 Triangle Error", MB_OK | MB_ICONERROR);
        return -1;
    }
}
