#ifdef _WIN32

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <cwchar>

#include <windows.h>

#include <d2d1effects.h>
#include <dispatcherqueue.h>
#include <dwmapi.h>
#include <roapi.h>
#include <windows.foundation.h>
#include <windows.graphics.effects.h>
#include <windows.graphics.effects.interop.h>
#include <windows.ui.composition.desktop.h>
#include <windows.ui.composition.h>
#include <windows.ui.composition.interop.h>
#include <winstring.h>
#include <wrl.h>

#include <QAbstractNativeEventFilter>
#include <QDebug>
#include <QEvent>
#include <QGuiApplication>
#include <QPlatformSurfaceEvent>

#elif defined(__linux__)

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <vector>

#include <QEvent>
#include <QGuiApplication>
#include <QPainterPath>
#include <QPlatformSurfaceEvent>
#include <QRegion>
#include <QtGui/qguiapplication_platform.h>

#else

#include <QEvent>
#include <QPlatformSurfaceEvent>

#endif

#include "WindowBlurHelper.h"

#ifdef _WIN32

namespace
{
    using Microsoft::WRL::ComPtr;
    namespace Comp    = ABI::Windows::UI::Composition;
    namespace CompDsk = ABI::Windows::UI::Composition::Desktop;
    namespace Effects = ABI::Windows::Graphics::Effects;
    namespace Found   = ABI::Windows::Foundation;
    namespace FoundN  = ABI::Windows::Foundation::Numerics;

    constexpr wchar_t backdrop_class_name[] = L"NemesisCompositionBackdropWindow";
    constexpr float blur_standard_deviation = 30.0f;

    enum AccentState
    {
        ACCENT_DISABLED                   = 0,
        ACCENT_ENABLE_GRADIENT            = 1,
        ACCENT_ENABLE_TRANSPARENTGRADIENT = 2,
        ACCENT_ENABLE_BLURBEHIND          = 3,
        ACCENT_ENABLE_ACRYLICBLURBEHIND   = 4,
        ACCENT_ENABLE_HOSTBACKDROP        = 5,
    };

    struct AccentPolicy
    {
        int AccentState;
        int AccentFlags;
        DWORD GradientColor;
        int AnimationId;
    };

    struct WindowCompositionAttributeData
    {
        int Attribute;
        PVOID Data;
        SIZE_T SizeOfData;
    };

    using SetWindowCompositionAttributeFn = BOOL(WINAPI*)(HWND, WindowCompositionAttributeData*);
    using CreateDispatcherQueueControllerFn
        = HRESULT(WINAPI*)(DispatcherQueueOptions, ABI::Windows::System::IDispatcherQueueController**);

    bool enableHostBackdropOnHwnd(HWND hwnd)
    {
        constexpr DWORD dwmwa_use_host_backdrop_brush = 17;
        BOOL use_host_backdrop                        = TRUE;
        HRESULT dwm_hr                                = DwmSetWindowAttribute(
            hwnd, dwmwa_use_host_backdrop_brush, &use_host_backdrop, sizeof(use_host_backdrop));

        static auto set_wca = reinterpret_cast<SetWindowCompositionAttributeFn>(
            GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetWindowCompositionAttribute"));

        bool wca_ok = false;

        if (set_wca)
        {
            AccentPolicy policy{};
            policy.AccentState   = ACCENT_ENABLE_HOSTBACKDROP;
            policy.AccentFlags   = 0;
            policy.GradientColor = 0;
            policy.AnimationId   = 0;

            WindowCompositionAttributeData data{};
            data.Attribute  = 19; // WCA_ACCENT_POLICY
            data.Data       = &policy;
            data.SizeOfData = sizeof(policy);
            wca_ok          = set_wca(hwnd, &data) != FALSE;
        }

        return SUCCEEDED(dwm_hr) || wca_ok;
    }

    class HStringRef
    {
    public:
        template <size_t N>
        explicit HStringRef(const wchar_t (&str)[N])
        {
            WindowsCreateStringReference(str, static_cast<UINT32>(N - 1), &header, &hstr);
        }

        HSTRING get() const
        {
            return hstr;
        }

    private:
        HSTRING_HEADER header{};
        HSTRING hstr = nullptr;
    };

    class GaussianBlurEffect : public Microsoft::WRL::RuntimeClass<
                                   Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::WinRtClassicComMix>,
                                   Effects::IGraphicsEffect,
                                   Effects::IGraphicsEffectSource,
                                   Effects::IGraphicsEffectD2D1Interop>
    {
    public:
        HRESULT RuntimeClassInitialize(Effects::IGraphicsEffectSource* effect_source, float amount)
        {
            source      = effect_source;
            blur_amount = amount;
            return RoGetActivationFactory(HStringRef(RuntimeClass_Windows_Foundation_PropertyValue).get(),
                                          IID_PPV_ARGS(&prop_factory));
        }

        IFACEMETHODIMP get_Name(HSTRING* out_name) override
        {
            return WindowsDuplicateString(name, out_name);
        }

        IFACEMETHODIMP put_Name(HSTRING new_name) override
        {
            WindowsDeleteString(name);
            name = nullptr;
            return WindowsDuplicateString(new_name, &name);
        }

        IFACEMETHODIMP GetEffectId(GUID* id) noexcept override
        {
            if (!id) return E_POINTER;

            *id = CLSID_D2D1GaussianBlur;
            return S_OK;
        }

        IFACEMETHODIMP
        GetNamedPropertyMapping(LPCWSTR prop_name,
                                UINT* index,
                                Effects::GRAPHICS_EFFECT_PROPERTY_MAPPING* mapping) noexcept override
        {
            if (!prop_name || !index || !mapping) return E_POINTER;

            if (std::wcscmp(prop_name, L"BlurAmount") == 0)
            {
                *index   = D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION;
                *mapping = Effects::GRAPHICS_EFFECT_PROPERTY_MAPPING_DIRECT;
                return S_OK;
            }

            if (std::wcscmp(prop_name, L"Optimization") == 0)
            {
                *index   = D2D1_GAUSSIANBLUR_PROP_OPTIMIZATION;
                *mapping = Effects::GRAPHICS_EFFECT_PROPERTY_MAPPING_DIRECT;
                return S_OK;
            }

            if (std::wcscmp(prop_name, L"BorderMode") == 0)
            {
                *index   = D2D1_GAUSSIANBLUR_PROP_BORDER_MODE;
                *mapping = Effects::GRAPHICS_EFFECT_PROPERTY_MAPPING_DIRECT;
                return S_OK;
            }

            return E_INVALIDARG;
        }

        IFACEMETHODIMP GetPropertyCount(UINT* count) noexcept override
        {
            if (!count) return E_POINTER;

            *count = 3;
            return S_OK;
        }

        IFACEMETHODIMP GetProperty(UINT index, Found::IPropertyValue** value) noexcept override
        {
            if (!value || !prop_factory) return E_POINTER;

            *value = nullptr;

            ComPtr<IInspectable> inspectable;
            HRESULT hr = E_INVALIDARG;

            switch (index)
            {
                case D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION:
                    hr = prop_factory->CreateSingle(blur_amount, &inspectable);
                    break;
                case D2D1_GAUSSIANBLUR_PROP_OPTIMIZATION:
                    hr = prop_factory->CreateUInt32(
                        static_cast<UINT32>(D2D1_GAUSSIANBLUR_OPTIMIZATION_BALANCED), &inspectable);
                    break;
                case D2D1_GAUSSIANBLUR_PROP_BORDER_MODE:
                    hr = prop_factory->CreateUInt32(static_cast<UINT32>(D2D1_BORDER_MODE_HARD), &inspectable);
                    break;
                default:
                    return E_INVALIDARG;
            }

            if (FAILED(hr)) return hr;

            return inspectable.CopyTo(value);
        }

        IFACEMETHODIMP GetSource(UINT index, Effects::IGraphicsEffectSource** out_source) noexcept override
        {
            if (!out_source) return E_POINTER;

            if (index != 0) return E_INVALIDARG;

            return source.CopyTo(out_source);
        }

        IFACEMETHODIMP GetSourceCount(UINT* count) noexcept override
        {
            if (!count) return E_POINTER;

            *count = 1;
            return S_OK;
        }

        ~GaussianBlurEffect() override
        {
            if (name)
            {
                WindowsDeleteString(name);
            }
        }

    private:
        HSTRING name      = nullptr;
        float blur_amount = blur_standard_deviation;
        ComPtr<Effects::IGraphicsEffectSource> source;
        ComPtr<Found::IPropertyValueStatics> prop_factory;
    };

    bool registerBackdropClass()
    {
        static bool registered = false;

        if (registered) return true;

        WNDCLASSEXW wc{};
        wc.cbSize        = sizeof(wc);
        wc.lpfnWndProc   = DefWindowProcW;
        wc.hInstance     = GetModuleHandleW(nullptr);
        wc.lpszClassName = backdrop_class_name;

        if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;

        registered = true;
        return true;
    }
}

struct WindowBlurHelper::Impl : public QAbstractNativeEventFilter
{
    HWND main_hwnd        = nullptr;
    HWND backdrop_hwnd    = nullptr;
    bool is_initialized   = false;
    bool init_failed      = false;
    bool is_enabled       = false;
    bool filter_installed = false;

    HMODULE core_messaging_module = nullptr;
    ComPtr<ABI::Windows::System::IDispatcherQueueController> dispatcher_queue_controller;
    ComPtr<Comp::ICompositor> compositor;
    ComPtr<Comp::ICompositor3> compositor3;
    ComPtr<Comp::ICompositor5> compositor5;
    ComPtr<Comp::ICompositor6> compositor6;
    ComPtr<CompDsk::ICompositorDesktopInterop> compositor_desktop;
    ComPtr<CompDsk::IDesktopWindowTarget> desktop_target;
    ComPtr<Comp::ISpriteVisual> sprite_visual;
    ComPtr<Comp::IVisual> root_visual;
    ComPtr<Comp::ICompositionRoundedRectangleGeometry> rounded_rect;

    ~Impl() override
    {
        cleanup();
    }

    void cleanup()
    {
        if (filter_installed && QGuiApplication::instance())
        {
            QGuiApplication::instance()->removeNativeEventFilter(this);
            filter_installed = false;
        }

        rounded_rect.Reset();
        root_visual.Reset();
        sprite_visual.Reset();
        desktop_target.Reset();
        compositor_desktop.Reset();
        compositor6.Reset();
        compositor5.Reset();
        compositor3.Reset();
        compositor.Reset();

        if (backdrop_hwnd)
        {
            DestroyWindow(backdrop_hwnd);
            backdrop_hwnd = nullptr;
        }

        dispatcher_queue_controller.Reset();

        if (core_messaging_module)
        {
            FreeLibrary(core_messaging_module);
            core_messaging_module = nullptr;
        }

        main_hwnd      = nullptr;
        is_initialized = false;
        is_enabled     = false;
    }

    bool ensureInitialized(HWND target_main_hwnd)
    {
        if (is_initialized && main_hwnd == target_main_hwnd) return true;

        if (init_failed && main_hwnd == target_main_hwnd) return false;

        if (is_initialized)
        {
            cleanup();
        }

        main_hwnd = target_main_hwnd;

        HRESULT hr = RoInitialize(RO_INIT_SINGLETHREADED);

        if (FAILED(hr) && hr != RPC_E_CHANGED_MODE)
        {
            qWarning() << "[WindowBlurHelper] RoInitialize failed:" << Qt::hex << hr;
            init_failed = true;
            return false;
        }

        core_messaging_module = LoadLibraryW(L"CoreMessaging.dll");

        if (!core_messaging_module)
        {
            qWarning() << "[WindowBlurHelper] Failed to load CoreMessaging.dll";
            init_failed = true;
            return false;
        }

        auto create_dq = reinterpret_cast<CreateDispatcherQueueControllerFn>(
            GetProcAddress(core_messaging_module, "CreateDispatcherQueueController"));

        if (!create_dq)
        {
            qWarning() << "[WindowBlurHelper] CreateDispatcherQueueController not found";
            init_failed = true;
            return false;
        }

        DispatcherQueueOptions dq_options{};
        dq_options.dwSize        = sizeof(dq_options);
        dq_options.threadType    = DQTYPE_THREAD_CURRENT;
        dq_options.apartmentType = DQTAT_COM_NONE;

        hr = create_dq(dq_options, &dispatcher_queue_controller);

        if (FAILED(hr))
        {
            qWarning() << "[WindowBlurHelper] CreateDispatcherQueueController failed:" << Qt::hex << hr;
            init_failed = true;
            return false;
        }

        ComPtr<IInspectable> compositor_insp;
        hr = RoActivateInstance(HStringRef(RuntimeClass_Windows_UI_Composition_Compositor).get(),
                                &compositor_insp);

        if (FAILED(hr))
        {
            qWarning() << "[WindowBlurHelper] RoActivateInstance(Compositor) failed:" << Qt::hex << hr;
            init_failed = true;
            return false;
        }

        if (FAILED(compositor_insp.As(&compositor)) || FAILED(compositor.As(&compositor3))
            || FAILED(compositor.As(&compositor5)) || FAILED(compositor.As(&compositor6))
            || FAILED(compositor.As(&compositor_desktop)))
        {
            qWarning() << "[WindowBlurHelper] Failed to QI Compositor interfaces";
            init_failed = true;
            return false;
        }

        if (!registerBackdropClass())
        {
            qWarning() << "[WindowBlurHelper] registerBackdropClass failed";
            init_failed = true;
            return false;
        }

        RECT rc{};
        GetWindowRect(main_hwnd, &rc);

        backdrop_hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT
                                            | WS_EX_NOREDIRECTIONBITMAP,
                                        backdrop_class_name,
                                        L"",
                                        WS_POPUP,
                                        rc.left,
                                        rc.top,
                                        rc.right - rc.left,
                                        rc.bottom - rc.top,
                                        nullptr,
                                        nullptr,
                                        GetModuleHandleW(nullptr),
                                        nullptr);

        if (!backdrop_hwnd)
        {
            qWarning() << "[WindowBlurHelper] CreateWindowExW failed:" << GetLastError();
            init_failed = true;
            return false;
        }

        if (!enableHostBackdropOnHwnd(backdrop_hwnd))
        {
            qWarning() << "[WindowBlurHelper] enableHostBackdropOnHwnd failed";
        }

        hr = compositor_desktop->CreateDesktopWindowTarget(backdrop_hwnd, TRUE, &desktop_target);

        if (FAILED(hr))
        {
            qWarning() << "[WindowBlurHelper] CreateDesktopWindowTarget failed:" << Qt::hex << hr;
            cleanup();
            init_failed = true;
            return false;
        }

        ComPtr<Comp::ICompositionEffectSourceParameterFactory> source_param_factory;
        hr = RoGetActivationFactory(
            HStringRef(RuntimeClass_Windows_UI_Composition_CompositionEffectSourceParameter).get(),
            IID_PPV_ARGS(&source_param_factory));

        if (FAILED(hr))
        {
            qWarning()
                << "[WindowBlurHelper] RoGetActivationFactory(CompositionEffectSourceParameter) failed:"
                << Qt::hex << hr;
            cleanup();
            init_failed = true;
            return false;
        }

        ComPtr<Comp::ICompositionEffectSourceParameter> source_param;
        hr = source_param_factory->Create(HStringRef(L"backdrop").get(), &source_param);

        if (FAILED(hr))
        {
            qWarning() << "[WindowBlurHelper] CompositionEffectSourceParameter::Create failed:" << Qt::hex
                       << hr;
            cleanup();
            init_failed = true;
            return false;
        }

        ComPtr<Effects::IGraphicsEffectSource> source_param_as_effect_source;
        hr = source_param.As(&source_param_as_effect_source);

        if (FAILED(hr))
        {
            cleanup();
            init_failed = true;
            return false;
        }

        ComPtr<GaussianBlurEffect> blur_effect;
        hr = Microsoft::WRL::MakeAndInitialize<GaussianBlurEffect>(
            &blur_effect, source_param_as_effect_source.Get(), blur_standard_deviation);

        if (FAILED(hr))
        {
            qWarning() << "[WindowBlurHelper] MakeAndInitialize(GaussianBlurEffect) failed:" << Qt::hex << hr;
            cleanup();
            init_failed = true;
            return false;
        }

        ComPtr<Effects::IGraphicsEffect> graphics_effect;
        hr = blur_effect.As(&graphics_effect);

        if (FAILED(hr))
        {
            cleanup();
            init_failed = true;
            return false;
        }

        ComPtr<Comp::ICompositionEffectFactory> effect_factory;
        hr = compositor->CreateEffectFactory(graphics_effect.Get(), &effect_factory);

        if (FAILED(hr))
        {
            qWarning() << "[WindowBlurHelper] CreateEffectFactory failed:" << Qt::hex << hr;
            cleanup();
            init_failed = true;
            return false;
        }

        ComPtr<Comp::ICompositionEffectBrush> effect_brush;
        hr = effect_factory->CreateBrush(&effect_brush);

        if (FAILED(hr))
        {
            qWarning() << "[WindowBlurHelper] EffectFactory::CreateBrush failed:" << Qt::hex << hr;
            cleanup();
            init_failed = true;
            return false;
        }

        ComPtr<Comp::ICompositionBackdropBrush> host_backdrop_brush;
        hr = compositor3->CreateHostBackdropBrush(&host_backdrop_brush);

        if (FAILED(hr))
        {
            qWarning() << "[WindowBlurHelper] CreateHostBackdropBrush failed:" << Qt::hex << hr;
            cleanup();
            init_failed = true;
            return false;
        }

        ComPtr<Comp::ICompositionBrush> host_backdrop_as_brush;
        hr = host_backdrop_brush.As(&host_backdrop_as_brush);

        if (FAILED(hr))
        {
            cleanup();
            init_failed = true;
            return false;
        }

        hr = effect_brush->SetSourceParameter(HStringRef(L"backdrop").get(), host_backdrop_as_brush.Get());

        if (FAILED(hr))
        {
            qWarning() << "[WindowBlurHelper] SetSourceParameter failed:" << Qt::hex << hr;
            cleanup();
            init_failed = true;
            return false;
        }

        ComPtr<Comp::ICompositionBrush> effect_as_brush;
        hr = effect_brush.As(&effect_as_brush);

        if (FAILED(hr))
        {
            cleanup();
            init_failed = true;
            return false;
        }

        hr = compositor->CreateSpriteVisual(&sprite_visual);

        if (FAILED(hr))
        {
            qWarning() << "[WindowBlurHelper] CreateSpriteVisual failed:" << Qt::hex << hr;
            cleanup();
            init_failed = true;
            return false;
        }

        hr = sprite_visual->put_Brush(effect_as_brush.Get());

        if (FAILED(hr))
        {
            cleanup();
            init_failed = true;
            return false;
        }

        hr = sprite_visual.As(&root_visual);

        if (FAILED(hr))
        {
            cleanup();
            init_failed = true;
            return false;
        }

        hr = compositor5->CreateRoundedRectangleGeometry(&rounded_rect);

        if (FAILED(hr))
        {
            qWarning() << "[WindowBlurHelper] CreateRoundedRectangleGeometry failed:" << Qt::hex << hr;
            cleanup();
            init_failed = true;
            return false;
        }

        ComPtr<Comp::ICompositionGeometry> rounded_rect_as_geometry;
        hr = rounded_rect.As(&rounded_rect_as_geometry);

        if (FAILED(hr))
        {
            cleanup();
            init_failed = true;
            return false;
        }

        ComPtr<Comp::ICompositionGeometricClip> geometric_clip;
        hr = compositor6->CreateGeometricClipWithGeometry(rounded_rect_as_geometry.Get(), &geometric_clip);

        if (FAILED(hr))
        {
            qWarning() << "[WindowBlurHelper] CreateGeometricClipWithGeometry failed:" << Qt::hex << hr;
            cleanup();
            init_failed = true;
            return false;
        }

        ComPtr<Comp::ICompositionClip> clip_as_composition_clip;
        hr = geometric_clip.As(&clip_as_composition_clip);

        if (FAILED(hr))
        {
            cleanup();
            init_failed = true;
            return false;
        }

        hr = root_visual->put_Clip(clip_as_composition_clip.Get());

        if (FAILED(hr))
        {
            cleanup();
            init_failed = true;
            return false;
        }

        ComPtr<Comp::ICompositionTarget> composition_target;
        hr = desktop_target.As(&composition_target);

        if (FAILED(hr))
        {
            cleanup();
            init_failed = true;
            return false;
        }

        hr = composition_target->put_Root(root_visual.Get());

        if (FAILED(hr))
        {
            qWarning() << "[WindowBlurHelper] put_Root failed:" << Qt::hex << hr;
            cleanup();
            init_failed = true;
            return false;
        }

        if (QGuiApplication::instance() && !filter_installed)
        {
            QGuiApplication::instance()->installNativeEventFilter(this);
            filter_installed = true;
        }

        is_initialized = true;
        return true;
    }

    void syncBackdropWindow()
    {
        if (!main_hwnd || !backdrop_hwnd) return;

        if (!is_enabled || !IsWindowVisible(main_hwnd) || IsIconic(main_hwnd))
        {
            if (IsWindowVisible(backdrop_hwnd))
            {
                ShowWindow(backdrop_hwnd, SW_HIDE);
            }

            return;
        }

        RECT rc{};

        if (!GetWindowRect(main_hwnd, &rc)) return;

        UINT flags = SWP_NOACTIVATE;

        if (!IsWindowVisible(backdrop_hwnd))
        {
            flags |= SWP_SHOWWINDOW;
        }

        SetWindowPos(
            backdrop_hwnd, main_hwnd, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top, flags);
    }

    void onSurfaceDestroyed()
    {
        cleanup();
    }

    bool nativeEventFilter(const QByteArray& event_type, void* message, qintptr* /*result*/) override
    {
        if (!is_initialized || !main_hwnd || !backdrop_hwnd) return false;

        if (event_type != "windows_generic_MSG" && event_type != "windows_dispatcher_MSG") return false;

        const auto* msg = static_cast<const MSG*>(message);

        if (!msg || msg->hwnd != main_hwnd) return false;

        switch (msg->message)
        {
            case WM_WINDOWPOSCHANGED:
            case WM_ACTIVATE:
                syncBackdropWindow();
                break;
            case WM_SHOWWINDOW:
                if (msg->wParam != FALSE)
                {
                    syncBackdropWindow();
                }
                else if (IsWindowVisible(backdrop_hwnd))
                {
                    ShowWindow(backdrop_hwnd, SW_HIDE);
                }

                break;
            case WM_SIZE:
                if (msg->wParam != SIZE_MINIMIZED)
                {
                    syncBackdropWindow();
                }
                else if (IsWindowVisible(backdrop_hwnd))
                {
                    ShowWindow(backdrop_hwnd, SW_HIDE);
                }

                break;
            case WM_DESTROY:
                cleanup();
                break;
            default:
                break;
        }

        return false;
    }
};

#elif defined(__linux__)

namespace
{
    QRegion buildRoundedRegion(qreal x, qreal y, qreal w, qreal h, qreal r)
    {
        const qreal clamped_x = std::max<qreal>(0.0, x);
        const qreal clamped_y = std::max<qreal>(0.0, y);
        const qreal clamped_w = std::max<qreal>(0.0, w - (clamped_x - x));
        const qreal clamped_h = std::max<qreal>(0.0, h - (clamped_y - y));

        if (clamped_w <= 1.0 || clamped_h <= 1.0) return {};

        const qreal clamped_r = std::clamp<qreal>(r, 0.0, std::min(clamped_w, clamped_h) * 0.5);
        QPainterPath path;
        path.addRoundedRect(QRectF(clamped_x, clamped_y, clamped_w, clamped_h), clamped_r, clamped_r);
        return QRegion(path.toFillPolygon().toPolygon());
    }

#if QT_CONFIG(xcb)
    struct XcbCookie
    {
        uint32_t sequence;
    };

    struct XcbInternAtomReply
    {
        uint8_t response_type;
        uint8_t pad0;
        uint16_t sequence;
        uint32_t length;
        uint32_t atom;
    };

    struct XcbGetPropertyReply
    {
        uint8_t response_type;
        uint8_t format;
        uint16_t sequence;
        uint32_t length;
        uint32_t type;
        uint32_t bytes_after;
        uint32_t value_len;
        uint8_t pad0[12];
    };

    struct XcbScreen
    {
        uint32_t root;
    };

    struct XcbScreenIterator
    {
        XcbScreen* data;
        int rem;
        int index;
    };

    constexpr uint8_t xcb_prop_mode_replace = 0;
    constexpr uint32_t xcb_atom_atom        = 4;
    constexpr uint32_t xcb_atom_cardinal    = 6;

    using XcbInternAtomFn      = XcbCookie (*)(void*, uint8_t, uint16_t, const char*);
    using XcbInternAtomReplyFn = XcbInternAtomReply* (*) (void*, XcbCookie, void**);
    using XcbChangePropertyFn
        = XcbCookie (*)(void*, uint8_t, uint32_t, uint32_t, uint32_t, uint8_t, uint32_t, const void*);
    using XcbDeletePropertyFn = XcbCookie (*)(void*, uint32_t, uint32_t);
    using XcbGetPropertyFn = XcbCookie (*)(void*, uint8_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
    using XcbGetPropertyReplyFn = XcbGetPropertyReply* (*) (void*, XcbCookie, void**);
    using XcbGetPropertyValueFn = void* (*) (const XcbGetPropertyReply*);
    using XcbGetSetupFn         = const void* (*) (void*);
    using XcbSetupRootsIterFn   = XcbScreenIterator (*)(const void*);
    using XcbFlushFn            = int (*)(void*);
#endif

#if QT_CONFIG(wayland) && QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    struct WlInterface;

    struct WlMessage
    {
        const char* name;
        const char* signature;
        const WlInterface** types;
    };

    struct WlInterface
    {
        const char* name;
        int version;
        int method_count;
        const WlMessage* methods;
        int event_count;
        const WlMessage* events;
    };

    struct WlRegistryListener
    {
        void (*global)(void* data, void* registry, uint32_t name, const char* interface, uint32_t version);
        void (*global_remove)(void* data, void* registry, uint32_t name);
    };

    constexpr uint32_t wl_display_get_registry_opcode    = 1;
    constexpr uint32_t wl_registry_bind_opcode           = 0;
    constexpr uint32_t wl_compositor_create_region_opcode = 1;
    constexpr uint32_t wl_region_destroy_opcode          = 0;
    constexpr uint32_t wl_region_add_opcode              = 1;
    constexpr uint32_t kde_blur_manager_create_opcode    = 0;
    constexpr uint32_t kde_blur_manager_unset_opcode     = 1;
    constexpr uint32_t kde_blur_commit_opcode            = 0;
    constexpr uint32_t kde_blur_set_region_opcode        = 1;
    constexpr uint32_t kde_blur_release_opcode           = 2;

    using WlDisplayCreateQueueFn     = void* (*) (void*);
    using WlEventQueueDestroyFn      = void (*)(void*);
    using WlDisplayRoundtripQueueFn  = int (*)(void*, void*);
    using WlDisplayFlushFn           = int (*)(void*);
    using WlProxyCreateWrapperFn     = void* (*) (void*);
    using WlProxyWrapperDestroyFn    = void (*)(void*);
    using WlProxySetQueueFn          = void (*)(void*, void*);
    using WlProxyAddListenerFn       = int (*)(void*, void (**)(void), void*);
    using WlProxyMarshalFn           = void (*)(void*, uint32_t, ...);
    using WlProxyMarshalCtorFn       = void* (*) (void*, uint32_t, const WlInterface*, ...);
    using WlProxyMarshalCtorVerFn    = void* (*) (void*, uint32_t, const WlInterface*, uint32_t, ...);
    using WlProxyDestroyFn           = void (*)(void*);
#endif
}

struct WindowBlurHelper::Impl
{
#if QT_CONFIG(xcb)
    void* xcb_lib                            = nullptr;
    void* xcb_conn                           = nullptr;
    XcbInternAtomFn intern_atom              = nullptr;
    XcbInternAtomReplyFn intern_atom_reply   = nullptr;
    XcbChangePropertyFn change_property      = nullptr;
    XcbDeletePropertyFn delete_property      = nullptr;
    XcbGetPropertyFn get_property            = nullptr;
    XcbGetPropertyReplyFn get_property_reply = nullptr;
    XcbGetPropertyValueFn get_property_value = nullptr;
    XcbGetSetupFn get_setup                  = nullptr;
    XcbSetupRootsIterFn setup_roots_iterator = nullptr;
    XcbFlushFn flush                         = nullptr;

    uint32_t blur_atom              = 0;
    uint32_t net_supported_atom     = 0;
    bool xcb_initialized            = false;
    bool xcb_init_failed            = false;
    bool xcb_compositor_checked     = false;
    bool xcb_compositor_supports    = false;
    bool xcb_property_set           = false;
    bool xcb_has_cached_geom        = false;
    uint32_t xcb_last_win_id        = 0;
    int xcb_last_x                  = 0;
    int xcb_last_y                  = 0;
    int xcb_last_w                  = 0;
    int xcb_last_h                  = 0;
    int xcb_last_r                  = 0;
#endif

#if QT_CONFIG(wayland) && QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    void* wl_lib                                   = nullptr;
    WlDisplayCreateQueueFn wl_create_queue         = nullptr;
    WlEventQueueDestroyFn wl_queue_destroy         = nullptr;
    WlDisplayRoundtripQueueFn wl_roundtrip_queue   = nullptr;
    WlDisplayFlushFn wl_flush                      = nullptr;
    WlProxyCreateWrapperFn wl_create_wrapper       = nullptr;
    WlProxyWrapperDestroyFn wl_wrapper_destroy     = nullptr;
    WlProxySetQueueFn wl_set_queue                 = nullptr;
    WlProxyAddListenerFn wl_add_listener           = nullptr;
    WlProxyMarshalFn wl_marshal                    = nullptr;
    WlProxyMarshalCtorFn wl_marshal_ctor           = nullptr;
    WlProxyMarshalCtorVerFn wl_marshal_ctor_ver    = nullptr;
    WlProxyDestroyFn wl_destroy                    = nullptr;
    const WlInterface* wl_registry_iface           = nullptr;
    const WlInterface* wl_region_iface             = nullptr;
    const WlInterface* wl_surface_iface            = nullptr;

    const WlInterface* blur_create_types[2]        = {};
    const WlInterface* blur_unset_types[1]         = {};
    const WlInterface* blur_set_region_types[1]    = {};
    WlMessage blur_manager_methods[2]              = {};
    WlMessage blur_methods[3]                      = {};
    WlInterface blur_manager_iface                 = {};
    WlInterface blur_iface                         = {};

    void* wl_blur_manager                          = nullptr;
    void* wl_blur_proxy                            = nullptr;
    void* wl_surface_ptr                           = nullptr;
    bool wl_initialized                            = false;
    bool wl_init_failed                            = false;
    bool wl_has_cached_geom                        = false;
    int wl_last_x                                  = 0;
    int wl_last_y                                  = 0;
    int wl_last_w                                  = 0;
    int wl_last_h                                  = 0;
    int wl_last_r                                  = 0;
#endif

    ~Impl()
    {
#if QT_CONFIG(wayland) && QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
        releaseWaylandBlur();

        if (wl_blur_manager && wl_destroy)
        {
            wl_destroy(wl_blur_manager);
            wl_blur_manager = nullptr;
        }

        if (wl_lib)
        {
            dlclose(wl_lib);
            wl_lib = nullptr;
        }
#endif

#if QT_CONFIG(xcb)
        if (xcb_lib)
        {
            dlclose(xcb_lib);
            xcb_lib = nullptr;
        }
#endif
    }

    void onSurfaceDestroyed()
    {
#if QT_CONFIG(wayland) && QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
        releaseWaylandBlur();
#endif

#if QT_CONFIG(xcb)
        xcb_property_set    = false;
        xcb_has_cached_geom = false;
        xcb_last_win_id     = 0;
#endif
    }

#if QT_CONFIG(xcb)
    uint32_t resolveAtom(void* conn, const char* atom_name) const
    {
        XcbCookie cookie = intern_atom(conn, 0, static_cast<uint16_t>(std::strlen(atom_name)), atom_name);
        XcbInternAtomReply* reply = intern_atom_reply(conn, cookie, nullptr);

        if (!reply) return 0;

        uint32_t atom = reply->atom;
        std::free(reply);
        return atom;
    }

    bool checkCompositorSupport(void* conn) const
    {
        if (!get_setup || !setup_roots_iterator || !get_property || !get_property_reply
            || !get_property_value || net_supported_atom == 0)
        {
            return false;
        }

        const void* setup = get_setup(conn);

        if (!setup) return false;

        XcbScreenIterator iter = setup_roots_iterator(setup);

        if (!iter.data || iter.rem <= 0) return false;

        XcbCookie cookie = get_property(conn, 0, iter.data->root, net_supported_atom, xcb_atom_atom, 0, 4096);
        XcbGetPropertyReply* reply = get_property_reply(conn, cookie, nullptr);

        if (!reply) return false;

        bool supported = false;

        if (reply->format == 32 && reply->value_len > 0)
        {
            const auto* atoms = static_cast<const uint32_t*>(get_property_value(reply));

            if (atoms)
            {
                for (uint32_t i = 0; i < reply->value_len; ++i)
                {
                    if (atoms[i] == blur_atom)
                    {
                        supported = true;
                        break;
                    }
                }
            }
        }

        std::free(reply);
        return supported;
    }

    bool ensureXcbInitialized(void* conn)
    {
        if (xcb_initialized && xcb_conn == conn) return true;

        if (xcb_init_failed || !conn) return false;

        if (!xcb_lib)
        {
            xcb_lib = dlopen("libxcb.so.1", RTLD_LAZY);

            if (!xcb_lib)
            {
                xcb_init_failed = true;
                return false;
            }

            intern_atom     = reinterpret_cast<XcbInternAtomFn>(dlsym(xcb_lib, "xcb_intern_atom"));
            intern_atom_reply
                = reinterpret_cast<XcbInternAtomReplyFn>(dlsym(xcb_lib, "xcb_intern_atom_reply"));
            change_property = reinterpret_cast<XcbChangePropertyFn>(dlsym(xcb_lib, "xcb_change_property"));
            delete_property = reinterpret_cast<XcbDeletePropertyFn>(dlsym(xcb_lib, "xcb_delete_property"));
            get_property    = reinterpret_cast<XcbGetPropertyFn>(dlsym(xcb_lib, "xcb_get_property"));
            get_property_reply
                = reinterpret_cast<XcbGetPropertyReplyFn>(dlsym(xcb_lib, "xcb_get_property_reply"));
            get_property_value
                = reinterpret_cast<XcbGetPropertyValueFn>(dlsym(xcb_lib, "xcb_get_property_value"));
            get_setup = reinterpret_cast<XcbGetSetupFn>(dlsym(xcb_lib, "xcb_get_setup"));
            setup_roots_iterator
                = reinterpret_cast<XcbSetupRootsIterFn>(dlsym(xcb_lib, "xcb_setup_roots_iterator"));
            flush = reinterpret_cast<XcbFlushFn>(dlsym(xcb_lib, "xcb_flush"));

            if (!intern_atom || !intern_atom_reply || !change_property || !delete_property || !flush)
            {
                xcb_init_failed = true;
                return false;
            }
        }

        blur_atom = resolveAtom(conn, "_KDE_NET_WM_BLUR_BEHIND_REGION");

        if (blur_atom == 0)
        {
            xcb_init_failed = true;
            return false;
        }

        net_supported_atom     = resolveAtom(conn, "_NET_SUPPORTED");
        xcb_conn               = conn;
        xcb_compositor_checked = false;
        xcb_initialized        = true;
        return true;
    }

    bool updateX11Blur(QWindow* window,
                       void* conn,
                       qreal bg_x,
                       qreal bg_y,
                       qreal bg_width,
                       qreal bg_height,
                       qreal bg_radius,
                       bool enabled,
                       bool force_refresh)
    {
        if (!window->handle()) return false;

        if (!enabled || bg_width <= 1.0 || bg_height <= 1.0)
        {
            if (xcb_property_set && xcb_initialized && conn)
            {
                const auto win_id = static_cast<uint32_t>(window->winId());
                delete_property(conn, win_id, blur_atom);
                flush(conn);
                xcb_property_set    = false;
                xcb_has_cached_geom = false;
            }

            return false;
        }

        if (!ensureXcbInitialized(conn)) return false;

        if (force_refresh || !xcb_compositor_checked)
        {
            xcb_compositor_supports = checkCompositorSupport(conn);
            xcb_compositor_checked  = true;
        }

        const auto win_id = static_cast<uint32_t>(window->winId());

        if (!xcb_compositor_supports)
        {
            if (xcb_property_set)
            {
                delete_property(conn, win_id, blur_atom);
                flush(conn);
                xcb_property_set    = false;
                xcb_has_cached_geom = false;
            }

            return false;
        }

        const qreal dpr = window->devicePixelRatio();
        const qreal px_x = bg_x * dpr;
        const qreal px_y = bg_y * dpr;
        const qreal px_w = bg_width * dpr;
        const qreal px_h = bg_height * dpr;
        const qreal px_r = bg_radius * dpr;

        const int qx = static_cast<int>(std::lround(px_x));
        const int qy = static_cast<int>(std::lround(px_y));
        const int qw = static_cast<int>(std::lround(px_w));
        const int qh = static_cast<int>(std::lround(px_h));
        const int qr = static_cast<int>(std::lround(px_r));

        if (!force_refresh && xcb_property_set && xcb_has_cached_geom && xcb_last_win_id == win_id
            && xcb_last_x == qx && xcb_last_y == qy && xcb_last_w == qw && xcb_last_h == qh
            && xcb_last_r == qr)
        {
            return true;
        }

        const QRegion region = buildRoundedRegion(px_x, px_y, px_w, px_h, px_r);
        std::vector<uint32_t> data;
        data.reserve(static_cast<size_t>(region.rectCount()) * 4);

        for (const QRect& rect : region)
        {
            const int rx = std::max(0, rect.x());
            const int ry = std::max(0, rect.y());
            const int rw = rect.width() - (rx - rect.x());
            const int rh = rect.height() - (ry - rect.y());

            if (rw <= 0 || rh <= 0) continue;

            data.push_back(static_cast<uint32_t>(rx));
            data.push_back(static_cast<uint32_t>(ry));
            data.push_back(static_cast<uint32_t>(rw));
            data.push_back(static_cast<uint32_t>(rh));
        }

        if (data.empty())
        {
            if (xcb_property_set)
            {
                delete_property(conn, win_id, blur_atom);
                flush(conn);
                xcb_property_set    = false;
                xcb_has_cached_geom = false;
            }

            return false;
        }

        change_property(conn,
                        xcb_prop_mode_replace,
                        win_id,
                        blur_atom,
                        xcb_atom_cardinal,
                        32,
                        static_cast<uint32_t>(data.size()),
                        data.data());
        flush(conn);

        xcb_property_set    = true;
        xcb_has_cached_geom = true;
        xcb_last_win_id     = win_id;
        xcb_last_x          = qx;
        xcb_last_y          = qy;
        xcb_last_w          = qw;
        xcb_last_h          = qh;
        xcb_last_r          = qr;
        return true;
    }
#endif

#if QT_CONFIG(wayland) && QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    static void handleWaylandGlobal(
        void* data, void* registry, uint32_t name, const char* interface, uint32_t version)
    {
        auto* self = static_cast<Impl*>(data);

        if (!self || self->wl_blur_manager || !interface) return;

        if (std::strcmp(interface, "org_kde_kwin_blur_manager") == 0)
        {
            const uint32_t bind_version = std::min<uint32_t>(version, 1);
            self->wl_blur_manager       = self->wl_marshal_ctor_ver(registry,
                                                              wl_registry_bind_opcode,
                                                              &self->blur_manager_iface,
                                                              bind_version,
                                                              name,
                                                              self->blur_manager_iface.name,
                                                              bind_version,
                                                              nullptr);
        }
    }

    static void handleWaylandGlobalRemove(void* /*data*/, void* /*registry*/, uint32_t /*name*/) {}

    void releaseWaylandBlur()
    {
        if (wl_blur_proxy && wl_marshal && wl_destroy)
        {
            wl_marshal(wl_blur_proxy, kde_blur_release_opcode);
            wl_destroy(wl_blur_proxy);
        }

        wl_blur_proxy      = nullptr;
        wl_surface_ptr     = nullptr;
        wl_has_cached_geom = false;
    }

    bool ensureWaylandInitialized(void* display)
    {
        if (wl_initialized) return wl_blur_manager != nullptr;

        if (wl_init_failed || !display) return false;

        wl_lib = dlopen("libwayland-client.so.0", RTLD_LAZY);

        if (!wl_lib)
        {
            wl_init_failed = true;
            return false;
        }

        wl_create_queue = reinterpret_cast<WlDisplayCreateQueueFn>(dlsym(wl_lib, "wl_display_create_queue"));
        wl_queue_destroy = reinterpret_cast<WlEventQueueDestroyFn>(dlsym(wl_lib, "wl_event_queue_destroy"));
        wl_roundtrip_queue
            = reinterpret_cast<WlDisplayRoundtripQueueFn>(dlsym(wl_lib, "wl_display_roundtrip_queue"));
        wl_flush = reinterpret_cast<WlDisplayFlushFn>(dlsym(wl_lib, "wl_display_flush"));
        wl_create_wrapper
            = reinterpret_cast<WlProxyCreateWrapperFn>(dlsym(wl_lib, "wl_proxy_create_wrapper"));
        wl_wrapper_destroy
            = reinterpret_cast<WlProxyWrapperDestroyFn>(dlsym(wl_lib, "wl_proxy_wrapper_destroy"));
        wl_set_queue    = reinterpret_cast<WlProxySetQueueFn>(dlsym(wl_lib, "wl_proxy_set_queue"));
        wl_add_listener = reinterpret_cast<WlProxyAddListenerFn>(dlsym(wl_lib, "wl_proxy_add_listener"));
        wl_marshal      = reinterpret_cast<WlProxyMarshalFn>(dlsym(wl_lib, "wl_proxy_marshal"));
        wl_marshal_ctor
            = reinterpret_cast<WlProxyMarshalCtorFn>(dlsym(wl_lib, "wl_proxy_marshal_constructor"));
        wl_marshal_ctor_ver = reinterpret_cast<WlProxyMarshalCtorVerFn>(
            dlsym(wl_lib, "wl_proxy_marshal_constructor_versioned"));
        wl_destroy        = reinterpret_cast<WlProxyDestroyFn>(dlsym(wl_lib, "wl_proxy_destroy"));
        wl_registry_iface = static_cast<const WlInterface*>(dlsym(wl_lib, "wl_registry_interface"));
        wl_region_iface   = static_cast<const WlInterface*>(dlsym(wl_lib, "wl_region_interface"));
        wl_surface_iface  = static_cast<const WlInterface*>(dlsym(wl_lib, "wl_surface_interface"));

        if (!wl_create_queue || !wl_queue_destroy || !wl_roundtrip_queue || !wl_flush || !wl_create_wrapper
            || !wl_wrapper_destroy || !wl_set_queue || !wl_add_listener || !wl_marshal || !wl_marshal_ctor
            || !wl_marshal_ctor_ver || !wl_destroy || !wl_registry_iface || !wl_region_iface
            || !wl_surface_iface)
        {
            wl_init_failed = true;
            return false;
        }

        blur_create_types[0]     = &blur_iface;
        blur_create_types[1]     = wl_surface_iface;
        blur_unset_types[0]      = wl_surface_iface;
        blur_set_region_types[0] = wl_region_iface;

        blur_manager_methods[0] = {"create", "no", blur_create_types};
        blur_manager_methods[1] = {"unset", "o", blur_unset_types};

        blur_methods[0] = {"commit", "", nullptr};
        blur_methods[1] = {"set_region", "?o", blur_set_region_types};
        blur_methods[2] = {"release", "", nullptr};

        blur_manager_iface = {"org_kde_kwin_blur_manager", 1, 2, blur_manager_methods, 0, nullptr};
        blur_iface         = {"org_kde_kwin_blur", 1, 3, blur_methods, 0, nullptr};

        void* queue = wl_create_queue(display);

        if (!queue)
        {
            wl_init_failed = true;
            return false;
        }

        void* display_wrapper = wl_create_wrapper(display);

        if (!display_wrapper)
        {
            wl_queue_destroy(queue);
            wl_init_failed = true;
            return false;
        }

        wl_set_queue(display_wrapper, queue);
        void* registry
            = wl_marshal_ctor(display_wrapper, wl_display_get_registry_opcode, wl_registry_iface, nullptr);

        if (registry)
        {
            static const WlRegistryListener listener = {&handleWaylandGlobal, &handleWaylandGlobalRemove};
            wl_add_listener(registry, reinterpret_cast<void (**)(void)>(const_cast<WlRegistryListener*>(&listener)), this);
            wl_roundtrip_queue(display, queue);

            if (wl_blur_manager)
            {
                wl_set_queue(wl_blur_manager, nullptr);
            }

            wl_destroy(registry);
        }

        wl_wrapper_destroy(display_wrapper);
        wl_queue_destroy(queue);
        wl_initialized = true;
        return wl_blur_manager != nullptr;
    }

    bool updateWaylandBlur(QWindow* window,
                           void* display,
                           void* compositor,
                           qreal bg_x,
                           qreal bg_y,
                           qreal bg_width,
                           qreal bg_height,
                           qreal bg_radius,
                           bool enabled,
                           bool force_refresh)
    {
        if (!window->handle() || !display || !compositor) return false;

        if (!enabled || bg_width <= 1.0 || bg_height <= 1.0)
        {
            if (wl_blur_manager && (wl_blur_proxy || wl_surface_ptr))
            {
                void* surface = reinterpret_cast<void*>(window->winId());
                releaseWaylandBlur();

                if (surface)
                {
                    wl_marshal(wl_blur_manager, kde_blur_manager_unset_opcode, surface);
                    wl_flush(display);
                    window->requestUpdate();
                }
            }

            return false;
        }

        if (!ensureWaylandInitialized(display)) return false;

        void* surface = reinterpret_cast<void*>(window->winId());

        if (!surface) return false;

        if (wl_surface_ptr != surface)
        {
            releaseWaylandBlur();
        }

        const int qx = static_cast<int>(std::lround(bg_x));
        const int qy = static_cast<int>(std::lround(bg_y));
        const int qw = static_cast<int>(std::lround(bg_width));
        const int qh = static_cast<int>(std::lround(bg_height));
        const int qr = static_cast<int>(std::lround(bg_radius));

        if (!force_refresh && wl_blur_proxy && wl_has_cached_geom && wl_surface_ptr == surface
            && wl_last_x == qx && wl_last_y == qy && wl_last_w == qw && wl_last_h == qh && wl_last_r == qr)
        {
            return true;
        }

        const QRegion region = buildRoundedRegion(bg_x, bg_y, bg_width, bg_height, bg_radius);

        if (region.isEmpty())
        {
            if (wl_blur_proxy || wl_surface_ptr == surface)
            {
                releaseWaylandBlur();
                wl_marshal(wl_blur_manager, kde_blur_manager_unset_opcode, surface);
                wl_flush(display);
                window->requestUpdate();
            }

            return false;
        }

        void* wl_region = wl_marshal_ctor(compositor, wl_compositor_create_region_opcode, wl_region_iface, nullptr);

        if (!wl_region) return false;

        for (const QRect& rect : region)
        {
            const int32_t rx = static_cast<int32_t>(std::max(0, rect.x()));
            const int32_t ry = static_cast<int32_t>(std::max(0, rect.y()));
            const int32_t rw = static_cast<int32_t>(rect.width() - (rx - rect.x()));
            const int32_t rh = static_cast<int32_t>(rect.height() - (ry - rect.y()));

            if (rw <= 0 || rh <= 0) continue;

            wl_marshal(wl_region, wl_region_add_opcode, rx, ry, rw, rh);
        }

        if (!wl_blur_proxy)
        {
            wl_blur_proxy
                = wl_marshal_ctor(wl_blur_manager, kde_blur_manager_create_opcode, &blur_iface, nullptr, surface);
            wl_surface_ptr = surface;
        }

        if (wl_blur_proxy)
        {
            wl_marshal(wl_blur_proxy, kde_blur_set_region_opcode, wl_region);
            wl_marshal(wl_blur_proxy, kde_blur_commit_opcode);
        }

        wl_marshal(wl_region, wl_region_destroy_opcode);
        wl_destroy(wl_region);
        wl_flush(display);
        window->requestUpdate();

        if (!wl_blur_proxy) return false;

        wl_has_cached_geom = true;
        wl_last_x          = qx;
        wl_last_y          = qy;
        wl_last_w          = qw;
        wl_last_h          = qh;
        wl_last_r          = qr;
        return true;
    }
#endif
};

#else

struct WindowBlurHelper::Impl
{
    void onSurfaceDestroyed() {}
};

#endif

WindowBlurHelper::WindowBlurHelper(QObject* parent)
    : QObject{parent}
    , impl(std::make_unique<Impl>())
{
}

WindowBlurHelper::~WindowBlurHelper()
{
    if (tracked_window)
    {
        tracked_window->removeEventFilter(this);
    }
}

bool WindowBlurHelper::isBlurActive() const
{
    return blur_active;
}

void WindowBlurHelper::setBlurActive(bool active)
{
    if (blur_active == active) return;

    blur_active = active;
    emit blurActiveChanged();
}

void WindowBlurHelper::trackWindow(QWindow* window)
{
    if (tracked_window == window) return;

    if (tracked_window)
    {
        tracked_window->removeEventFilter(this);
        disconnect(tracked_window, nullptr, this, nullptr);
    }

    tracked_window = window;

    if (tracked_window)
    {
        tracked_window->installEventFilter(this);
        connect(tracked_window, &QWindow::screenChanged, this, [this]() { applyBlur(true); });
    }
}

bool WindowBlurHelper::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == tracked_window && event)
    {
        switch (event->type())
        {
            case QEvent::DevicePixelRatioChange:
                applyBlur(true);
                break;
            case QEvent::Expose:
            case QEvent::Show:
                if (tracked_window && tracked_window->isExposed())
                {
                    applyBlur(true);
                }

                break;
            case QEvent::PlatformSurface:
            {
                const auto* surface_event = static_cast<const QPlatformSurfaceEvent*>(event);

                if (surface_event->surfaceEventType() == QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed)
                {
                    impl->onSurfaceDestroyed();
                    setBlurActive(false);
                }

                break;
            }
            default:
                break;
        }
    }

    return QObject::eventFilter(watched, event);
}

void WindowBlurHelper::updateBlur(
    QWindow* window, qreal bg_x, qreal bg_y, qreal bg_width, qreal bg_height, qreal bg_radius, bool enabled)
{
    if (!window) return;

    trackWindow(window);
    last_x       = bg_x;
    last_y       = bg_y;
    last_width   = bg_width;
    last_height  = bg_height;
    last_radius  = bg_radius;
    last_enabled = enabled;
    applyBlur(false);
}

void WindowBlurHelper::applyBlur(bool force_refresh)
{
    QWindow* window = tracked_window.data();

    if (!window) return;

#ifdef _WIN32
    Q_UNUSED(force_refresh);

    HWND hwnd = reinterpret_cast<HWND>(window->winId());

    if (!hwnd) return;

    if (!last_enabled || last_width <= 1.0 || last_height <= 1.0)
    {
        impl->is_enabled = false;
        impl->syncBackdropWindow();
        setBlurActive(false);
        return;
    }

    if (!impl->ensureInitialized(hwnd))
    {
        setBlurActive(false);
        return;
    }

    const qreal dpr = window->devicePixelRatio();
    const float x   = static_cast<float>(last_x * dpr);
    const float y   = static_cast<float>(last_y * dpr);
    const float w   = static_cast<float>(last_width * dpr);
    const float h   = static_cast<float>(last_height * dpr);
    const float r   = static_cast<float>(last_radius * dpr);

    impl->root_visual->put_Offset(FoundN::Vector3{x, y, 0.0f});
    impl->root_visual->put_Size(FoundN::Vector2{w, h});
    impl->rounded_rect->put_Size(FoundN::Vector2{w, h});
    impl->rounded_rect->put_CornerRadius(FoundN::Vector2{r, r});

    impl->is_enabled = true;
    impl->syncBackdropWindow();
    setBlurActive(true);
#elif defined(__linux__)
    bool active = false;

#if QT_CONFIG(wayland) && QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    if (auto* wl_app = qGuiApp ? qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>() : nullptr)
    {
        active = impl->updateWaylandBlur(window,
                                         wl_app->display(),
                                         wl_app->compositor(),
                                         last_x,
                                         last_y,
                                         last_width,
                                         last_height,
                                         last_radius,
                                         last_enabled,
                                         force_refresh);
        setBlurActive(active);
        return;
    }
#endif

#if QT_CONFIG(xcb)
    if (auto* x11_app = qGuiApp ? qGuiApp->nativeInterface<QNativeInterface::QX11Application>() : nullptr)
    {
        active = impl->updateX11Blur(window,
                                     x11_app->connection(),
                                     last_x,
                                     last_y,
                                     last_width,
                                     last_height,
                                     last_radius,
                                     last_enabled,
                                     force_refresh);
        setBlurActive(active);
        return;
    }
#endif

    Q_UNUSED(force_refresh);
    setBlurActive(active);
#else
    Q_UNUSED(force_refresh);
    setBlurActive(false);
#endif
}
