#include "AppController.h"
#include "Hud.h"
#include "NativeTests.h"
#include "Updates.h"
#undef GetCurrentTime
#include <winrt/Microsoft.UI.Xaml.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include <winrt/Microsoft.UI.Xaml.Markup.h>
#include <winrt/Microsoft.UI.Xaml.XamlTypeInfo.h>
#include <winrt/Windows.UI.Xaml.Interop.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <winrt/Microsoft.UI.Windowing.h>
#include <winrt/Microsoft.UI.Dispatching.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.UI.Text.h>
#include <microsoft.ui.xaml.window.h>

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Media;
namespace {
constexpr UINT TrayMessage=WM_APP+3;
bool smokeLaunch=false;
void stage(const std::wstring& text){if(smokeLaunch)flow::atomicWrite(std::filesystem::path(flow::exePath()).parent_path()/L"ui-stage.txt",text);}
LONG CALLBACK crashEvidence(EXCEPTION_POINTERS* error){
    if(!smokeLaunch||!error||!error->ExceptionRecord||error->ExceptionRecord->ExceptionCode!=EXCEPTION_ACCESS_VIOLATION)return EXCEPTION_CONTINUE_SEARCH;
    try{flow::Json report;auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        report.Insert(L"code",flow::JValue::CreateNumberValue(error->ExceptionRecord->ExceptionCode));
        report.Insert(L"moduleOffset",flow::JValue::CreateNumberValue(double(reinterpret_cast<uintptr_t>(error->ExceptionRecord->ExceptionAddress)-base)));
        void* frames[32]{};USHORT count=CaptureStackBackTrace(0,32,frames,nullptr);winrt::Windows::Data::Json::JsonArray offsets;
        for(USHORT i=0;i<count;++i){MEMORY_BASIC_INFORMATION region{};if(VirtualQuery(frames[i],&region,sizeof(region))&&region.AllocationBase==reinterpret_cast<void*>(base))offsets.Append(flow::JValue::CreateNumberValue(double(reinterpret_cast<uintptr_t>(frames[i])-base)));}
        report.Insert(L"stackOffsets",offsets);flow::atomicWrite(std::filesystem::path(flow::exePath()).parent_path()/L"ui-crash.json",std::wstring(report.Stringify()));
    }catch(...){}return EXCEPTION_CONTINUE_SEARCH;
}
struct App : ApplicationT<App,winrt::Microsoft::UI::Xaml::Markup::IXamlMetadataProvider> {
    winrt::Microsoft::UI::Xaml::XamlTypeInfo::XamlControlsXamlMetaDataProvider metadata{nullptr};
    Window window{nullptr};NavigationView navigation{nullptr};StackPanel content{nullptr};TextBlock status{nullptr},updateStatus{nullptr},connectionText{nullptr},captureText{nullptr};
    SymbolIcon connectionIcon{nullptr},captureIcon{nullptr};Border connectionBadge{nullptr},captureBadge{nullptr};
    Button updateAction{nullptr},primaryAction{nullptr};
    double nextUpdateCheck=0;std::wstring announcedUpdate,startupNotice,noticePage=L"About";uint64_t noticedSession=0;
    DispatcherTimer timer{nullptr};HWND hwnd{};NOTIFYICONDATAW tray{};HICON icon{};flow::Hud hud;flow::Updates updates;
    std::unique_ptr<flow::AppController> controller;
    std::wstring page=L"Home";UINT taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");double nextTrayCheck=0;
    bool background=false,preview=false,smoke=false,quitting=false,trayReady=false,tickActive=false;unsigned hotkeyChoice=0;double launched=flow::now();
    std::vector<std::pair<std::wstring,std::wstring>> devices;
    flow::Json uiChecks;int smokePhase=0;double smokeNext=0;TextBox searchBox{nullptr};StackPanel historyList{nullptr};
    App(){
        UnhandledException([this](auto&&,auto&& e){
            try{if(smokeLaunch)flow::atomicWrite(std::filesystem::path(flow::exePath()).parent_path()/L"ui-startup-error.txt",std::wstring(e.Message()));
                if(controller){controller->lastError=E_FAIL;controller->fail(L"A window operation failed. Your saved text is safe in History.");e.Handled(true);}}
            catch(...){}
        });
    }
    auto provider(){if(!metadata)metadata=winrt::Microsoft::UI::Xaml::XamlTypeInfo::XamlControlsXamlMetaDataProvider();return metadata;}
    winrt::Microsoft::UI::Xaml::Markup::IXamlType GetXamlType(winrt::Windows::UI::Xaml::Interop::TypeName const& type){return provider().GetXamlType(type);}
    winrt::Microsoft::UI::Xaml::Markup::IXamlType GetXamlType(hstring const& name){return provider().GetXamlType(name);}
    com_array<winrt::Microsoft::UI::Xaml::Markup::XmlnsDefinition> GetXmlnsDefinitions(){return provider().GetXmlnsDefinitions();}
    void recover(long code)noexcept{try{if(controller){controller->lastError=code;controller->fail(L"An operation failed. Your saved text remains in History.");}hud.update(flow::State::error,0);}catch(...){}}
    template<typename F>void safely(F fn)noexcept{if(quitting)return;try{fn();}catch(const hresult_error& e){recover(e.code().value);}catch(...){recover(E_FAIL);}}
    static TextBlock label(const std::wstring& value,double size=14,bool muted=false){
        TextBlock t;t.Text(value);t.FontSize(size);t.TextWrapping(TextWrapping::Wrap);if(muted)t.Opacity(0.68);return t;
    }
    static TextBlock heading(const std::wstring& value,double size=28){auto t=label(value,size);t.FontWeight(winrt::Windows::UI::Text::FontWeight{600});return t;}
    static SolidColorBrush green(){return SolidColorBrush(winrt::Windows::UI::Color{255,84,139,120});}
    static SolidColorBrush tint(BYTE r,BYTE g,BYTE b,BYTE alpha=255){return SolidColorBrush(winrt::Windows::UI::Color{alpha,r,g,b});}
    static Border card(UIElement const& child){Border b;b.CornerRadius({10,10,10,10});b.Padding({20,18,20,18});b.BorderThickness({1,1,1,1});b.BorderBrush(tint(128,128,128,35));b.Background(tint(128,128,128,8));b.Child(child);return b;}
    static StackPanel sectionTitle(Symbol symbol,const std::wstring& title){StackPanel p;p.Orientation(Orientation::Horizontal);p.Spacing(10);SymbolIcon icon;icon.Symbol(symbol);icon.Foreground(green());p.Children().Append(icon);p.Children().Append(heading(title,17));return p;}
    void connectionBadges(){
        StackPanel row;row.Orientation(Orientation::Horizontal);row.Spacing(10);
        auto badge=[&](Border& border,SymbolIcon& icon,TextBlock& text){StackPanel p;p.Orientation(Orientation::Horizontal);p.Spacing(7);icon=SymbolIcon();icon.Width(16);icon.Height(16);text=label(L"",12);p.Children().Append(icon);p.Children().Append(text);border=Border();border.CornerRadius({6,6,6,6});border.Padding({10,6,10,6});border.Child(p);row.Children().Append(border);};
        badge(connectionBadge,connectionIcon,connectionText);badge(captureBadge,captureIcon,captureText);content.Children().Append(row);
    }
    template<typename F>Button button(const std::wstring& text,F fn,bool accent=false){
        Button b;b.Content(box_value(text));b.Padding({16,10,16,10});if(accent){b.Background(green());b.Foreground(SolidColorBrush(winrt::Windows::UI::Color{255,255,255,255}));}
        b.Click([this,fn](auto&&,auto&&){if(!quitting&&controller)safely(fn);});return b;
    }
    std::wstring shortcutText()const{const wchar_t* values[]{L"Ctrl + Alt + Space",L"Ctrl + Alt + D",L"Ctrl + F8",L"Ctrl + Space"};return values[std::min(hotkeyChoice,3u)];}
    bool busy()const{return controller&&flow::busy(controller->session.state);}
    void addTray(){
        tray.cbSize=sizeof(tray);tray.hWnd=hwnd;tray.uID=1;tray.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP|NIF_SHOWTIP;tray.uCallbackMessage=TrayMessage;tray.hIcon=icon?icon:LoadIconW(nullptr,IDI_APPLICATION);
        tray.uFlags|=NIF_GUID;
        tray.guidItem={0x8f0c79e5,0x6197,0x4eb7,{0x98,0x18,0x2e,0xac,0xc2,0x39,0x58,0xac}};
        wcscpy_s(tray.szTip,L"FlowGPT");trayReady=Shell_NotifyIconW(NIM_ADD,&tray)!=FALSE;
        if(trayReady){tray.uVersion=NOTIFYICON_VERSION_4;Shell_NotifyIconW(NIM_SETVERSION,&tray);}
    }
    void maintainTray(){
        if(flow::now()<nextTrayCheck)return;nextTrayCheck=flow::now()+5;
        NOTIFYICONDATAW probe=tray;probe.uFlags=NIF_GUID|NIF_TIP;
        if(!trayReady||!Shell_NotifyIconW(NIM_MODIFY,&probe)){trayReady=false;addTray();}
    }
    void hide(){if(trayReady)window.AppWindow().Hide();else if(controller){controller->message=L"Background icon is unavailable. Keep this window open or restart FlowGPT.";renderStatus();}}
    void OnLaunched(LaunchActivatedEventArgs const&){
        stage(L"OnLaunched entered");Resources().MergedDictionaries().Append(XamlControlsResources());
        std::wstring args=GetCommandLineW();background=args.find(L"--background")!=std::wstring::npos;smoke=args.find(L"--ui-smoke")!=std::wstring::npos;preview=smoke||args.find(L"--design-preview")!=std::wstring::npos;
        window=Window();window.Title(L"FlowGPT");window.as<IWindowNative>()->get_WindowHandle(&hwnd);
        SetWindowSubclass(hwnd,procedure,1,reinterpret_cast<DWORD_PTR>(this));
        window.AppWindow().Closing([this](auto&&,winrt::Microsoft::UI::Windowing::AppWindowClosingEventArgs const& e){if(!quitting){e.Cancel(true);safely([this]{hide();});}});
        icon=flow::waveformIcon();SendMessageW(hwnd,WM_SETICON,ICON_SMALL,reinterpret_cast<LPARAM>(icon));SendMessageW(hwnd,WM_SETICON,ICON_BIG,reinterpret_cast<LPARAM>(icon));
        MONITORINFO monitor{sizeof(monitor)};GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&monitor);UINT dpi=GetDpiForWindow(hwnd);
        int width=std::min(MulDiv(880,dpi,96),int(monitor.rcWork.right-monitor.rcWork.left)-40),height=std::min(MulDiv(650,dpi,96),int(monitor.rcWork.bottom-monitor.rcWork.top)-40);
        SetWindowPos(hwnd,nullptr,monitor.rcWork.left+(monitor.rcWork.right-monitor.rcWork.left-width)/2,monitor.rcWork.top+(monitor.rcWork.bottom-monitor.rcWork.top-height)/2,width,height,SWP_NOZORDER|SWP_NOACTIVATE);
        navigation=NavigationView();navigation.PaneDisplayMode(NavigationViewPaneDisplayMode::Left);navigation.OpenPaneLength(196);navigation.IsSettingsVisible(false);navigation.IsBackButtonVisible(NavigationViewBackButtonVisible::Collapsed);
        StackPanel brand;brand.Orientation(Orientation::Horizontal);brand.Spacing(10);brand.Margin({18,20,0,20});
        auto mark=winrt::Microsoft::UI::Xaml::Markup::XamlReader::Load(L"<Path xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Data='M3,12 L3,18 M9,7 L9,23 M15,3 L15,27 M21,7 L21,23 M27,12 L27,18' Stroke='#548B78' StrokeThickness='3' StrokeStartLineCap='Round' StrokeEndLineCap='Round' Width='30' Height='30'/>").as<UIElement>();
        brand.Children().Append(mark);brand.Children().Append(heading(L"FlowGPT",20));navigation.PaneHeader(brand);
        for(auto name:{L"Home",L"History",L"Settings",L"About"}){
            NavigationViewItem item;item.Content(box_value(name));item.Tag(box_value(name));SymbolIcon image;
            image.Symbol(name==std::wstring(L"Home")?Symbol::Home:name==std::wstring(L"History")?Symbol::Clock:name==std::wstring(L"Settings")?Symbol::Setting:Symbol::Help);item.Icon(image);navigation.MenuItems().Append(item);
        }
        navigation.SelectionChanged([this](auto&&,NavigationViewSelectionChangedEventArgs const& e){safely([&]{if(e.SelectedItem()){page=unbox_value<hstring>(e.SelectedItem().as<NavigationViewItem>().Tag());render();}});});
        ScrollViewer scroll;content=StackPanel();content.Padding({30,24,30,24});content.Spacing(16);content.MaxWidth(760);scroll.Content(content);navigation.Content(scroll);window.Content(navigation);
        try{window.SystemBackdrop(MicaBackdrop());}catch(...){}
        controller=std::make_unique<flow::AppController>(hwnd,preview);
        if(!preview){try{flow::StartupRegistration().synchronize();}catch(...){startupNotice=L"Startup could not be registered. Open Settings to retry.";}}
        controller->changed=[this]{if(quitting)return;render();hud.update(controller->session.state,controller->microphone.audio.level());};
        hud.finish=[this]{safely([this]{if(!controller)return;if(controller->session.state==flow::State::recording||controller->session.state==flow::State::starting)controller->finish();else controller->cancel();});};
        hud.showError=[this]{safely([this]{show();navigation.SelectedItem(navigation.MenuItems().GetAt(0));});};
        hotkeyChoice=unsigned(controller->store.settings.GetNamedNumber(L"shortcut",0));if(hotkeyChoice>3)hotkeyChoice=0;registerHotkey();
        auto appearance=controller->store.settings.GetNamedString(L"appearance",L"System");navigation.RequestedTheme(appearance==L"Dark"?ElementTheme::Dark:appearance==L"Light"?ElementTheme::Light:ElementTheme::Default);
        addTray();navigation.SelectedItem(navigation.MenuItems().GetAt(0));
        timer=DispatcherTimer();timer.Interval(std::chrono::milliseconds(50));timer.Tick([this](auto&&,auto&&){
            if(tickActive)return;tickActive=true;struct Reset{bool& value;~Reset(){value=false;}}reset{tickActive};
            safely([this]{if(!controller||quitting)return;maintainTray();controller->tick();renderStatus();hud.update(controller->session.state,controller->microphone.audio.level());dictationNotice();renderUpdates();automaticUpdates();if(smoke&&flow::now()-launched>12)verifyUI();});
        });timer.Start();render();window.Activate();stage(L"Window activated");if(background)hide();
    }
    void registerHotkey(){
        UnregisterHotKey(hwnd,1);UINT key=hotkeyChoice==1?'D':hotkeyChoice==2?VK_F8:VK_SPACE;
        UINT modifiers=hotkeyChoice>=2?MOD_CONTROL:MOD_CONTROL|MOD_ALT;controller->hotkeyReady=RegisterHotKey(hwnd,1,modifiers|MOD_NOREPEAT,key)!=FALSE;
    }
    void automaticUpdates(){
        if(preview||busy()||flow::now()-launched<10)return;
        auto state=updates.state();if(state.busy)return;
        if(state.available&&state.version!=announcedUpdate&&trayReady){
            NOTIFYICONDATAW notice=tray;notice.uFlags=NIF_INFO;notice.dwInfoFlags=NIIF_INFO|NIIF_NOSOUND;
            wcscpy_s(notice.szInfoTitle,L"FlowGPT update available");auto text=L"Version "+state.version+L" is ready. Click to download and update, or continue working.";
            wcsncpy_s(notice.szInfo,text.c_str(),_TRUNCATE);
            noticePage=L"About";if(Shell_NotifyIconW(NIM_MODIFY,&notice))announcedUpdate=state.version;
        }
        if(flow::now()>=nextUpdateCheck){nextUpdateCheck=flow::now()+6*60*60;updates.check();}
    }
    void dictationNotice(){
        auto& c=*controller;auto state=c.session.state;
        if(preview||!trayReady||flow::busy(state)||c.session.generation==noticedSession)return;
        bool error=state==flow::State::error;bool saved=state==flow::State::finished&&!c.session.local&&!c.result.empty();
        if(!error&&!saved)return;noticedSession=c.session.generation;noticePage=L"Home";
        NOTIFYICONDATAW n=tray;n.uFlags=NIF_INFO;n.dwInfoFlags=(error?NIIF_WARNING:NIIF_INFO)|NIIF_NOSOUND;
        wcscpy_s(n.szInfoTitle,error?L"FlowGPT needs attention":L"Your text is saved");wcsncpy_s(n.szInfo,c.message.c_str(),_TRUNCATE);Shell_NotifyIconW(NIM_MODIFY,&n);
    }
    void finishUIReport(){
        flow::Json report;report.Insert(L"checks",uiChecks);bool pass=true;for(auto p:uiChecks)pass=pass&&p.Value().GetBoolean();report.Insert(L"passed",flow::JValue::CreateBooleanValue(pass));
        flow::atomicWrite(std::filesystem::path(flow::exePath()).parent_path()/L"ui-smoke.json",std::wstring(report.Stringify()));quit();
    }
    void verifyUI(){
        if(flow::now()<smokeNext)return;stage(L"Verifying UI phase "+std::to_wstring(smokePhase));auto check=[&](const wchar_t* name,bool good){uiChecks.Insert(name,flow::JValue::CreateBooleanValue(good));};
        auto next=[&](int phase){smokePhase=phase;smokeNext=flow::now()+0.25;};
        if(smokePhase==0){
            check(background?L"startupWindowHidden":L"nativeWinUIWindowVisible",background?!IsWindowVisible(hwnd):IsWindowVisible(hwnd)!=FALSE);
            check(L"historyFixtureLoaded",controller->store.entries.size()==1);check(L"shortcutRegisteredInApp",controller->hotkeyReady);check(L"trayIconRegistered",trayReady);
        Shell_NotifyIconW(NIM_DELETE,&tray);trayReady=false;nextTrayCheck=0;maintainTray();
        check(L"trayIconRecoversAfterLoss",trayReady);
        SendMessageW(hwnd,taskbarCreated,0,0);check(L"trayIconRecoversAfterExplorerRestart",trayReady);
            controller->browser.connected=true;renderStatus();check(L"connectedBadgeIsGreen",connectionText&&connectionText.Text()==L"ChatGPT connected"&&connectionIcon.Symbol()==Symbol::Accept);
            controller->browser.connected=false;controller->browser.needsLogin=true;renderStatus();check(L"signedOutBadgeIsExplicit",connectionText&&connectionText.Text()==L"Sign in required");controller->browser.needsLogin=false;
            navigation.SelectedItem(navigation.MenuItems().GetAt(1));next(1);return;
        }
        if(smokePhase==1){
            bool ready=page==L"History"&&searchBox&&historyList;check(L"historyPageRenders",ready);if(!ready){finishUIReport();return;}
            searchBox.Text(L"PROJECT");next(2);return;
        }
        if(smokePhase==2){
            bool ready=historyList&&searchBox;check(L"historySearchControlsAvailable",ready);if(!ready){finishUIReport();return;}
            check(L"historySearchIgnoresEnglishCase",historyList.Children().Size()==1&&historyList.Children().GetAt(0).try_as<Border>());searchBox.Text(L"no-such-phrase");next(3);return;
        }
        if(smokePhase==3){
            bool ready=bool(historyList);check(L"historyEmptyControlsAvailable",ready);if(!ready){finishUIReport();return;}
            check(L"historySearchEmptyState",historyList.Children().Size()==1&&historyList.Children().GetAt(0).try_as<TextBlock>());
            navigation.SelectedItem(navigation.MenuItems().GetAt(2));next(4);return;
        }
        if(smokePhase==4){
            check(L"settingsPageRenders",page==L"Settings"&&content.Children().Size()>8);navigation.SelectedItem(navigation.MenuItems().GetAt(3));next(5);return;
        }
        check(L"aboutUpdateCheckVisible",page==L"About"&&updateAction);
        hotkeyChoice=3;registerHotkey();check(L"ctrlSpaceShortcutRegistered",controller->hotkeyReady);hotkeyChoice=0;registerHotkey();
        navigation.RequestedTheme(ElementTheme::Dark);check(L"darkThemeApplied",navigation.RequestedTheme()==ElementTheme::Dark);navigation.RequestedTheme(ElementTheme::Light);check(L"lightThemeApplied",navigation.RequestedTheme()==ElementTheme::Light);
        controller->changed=[]{throw std::runtime_error("Injected presentation error");};controller->cancel();check(L"presentationFailureContained",controller->lastError==E_FAIL);controller->changed=[this]{if(!quitting)render();};
        SendMessageW(hwnd,WM_SYSCOMMAND,SC_CLOSE,0);check(L"titleBarCloseKeepsTrayResident",!IsWindowVisible(hwnd)&&controller!=nullptr);show();check(L"hiddenWindowReopens",IsWindowVisible(hwnd)!=FALSE);
        finishUIReport();
    }
    static LRESULT CALLBACK procedure(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data){
        auto self=reinterpret_cast<App*>(data);if(!self)return DefSubclassProc(h,m,w,l);
        if(m==self->taskbarCreated){Shell_NotifyIconW(NIM_DELETE,&self->tray);self->trayReady=false;self->nextTrayCheck=0;self->maintainTray();return 0;}
        if(m==WM_GETMINMAXINFO){auto limits=reinterpret_cast<MINMAXINFO*>(l);UINT dpi=GetDpiForWindow(h);limits->ptMinTrackSize={MulDiv(680,dpi,96),MulDiv(480,dpi,96)};return 0;}
        if((m==WM_CLOSE||(m==WM_SYSCOMMAND&&(w&0xfff0)==SC_CLOSE))&&!self->quitting){self->safely([self]{self->hide();});return 0;}
        if(m==WM_HOTKEY&&self->controller){self->safely([self]{self->controller->begin();});return 0;}
        if(m==WM_POWERBROADCAST&&self->controller&&w==PBT_APMSUSPEND){self->safely([self]{if(self->busy())self->controller->cancel();});return TRUE;}
        if(m==TrayMessage){
            self->safely([&]{UINT event=LOWORD(l);if(event==WM_LBUTTONUP||event==NIN_SELECT){self->show();return;}
                if(event==NIN_BALLOONUSERCLICK){if(!self->busy()){self->show();self->navigation.SelectedItem(self->navigation.MenuItems().GetAt(self->noticePage==L"Home"?0:3));}return;}
                if(event==WM_CONTEXTMENU||event==WM_RBUTTONUP){HMENU menu=CreatePopupMenu();AppendMenuW(menu,MF_STRING,1,L"Open FlowGPT");AppendMenuW(menu,MF_STRING,2,L"Start / finish dictation");AppendMenuW(menu,MF_STRING,3,L"Connect ChatGPT");AppendMenuW(menu,MF_STRING,4,L"Quit FlowGPT");POINT p{};GetCursorPos(&p);SetForegroundWindow(h);int command=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,h,nullptr);DestroyMenu(menu);
                    if(command==1)self->show();if(command==2&&self->controller)self->controller->begin(true);if(command==3&&self->controller)self->controller->browser.show();if(command==4)self->quit();}});
            return 0;
        }
        if(m==RegisterWindowMessageW(L"TaskbarCreated")){self->safely([self]{self->addTray();});return 0;}
        return DefSubclassProc(h,m,w,l);
    }
    void show(){window.AppWindow().Show();window.Activate();render();}
    void quit(){if(quitting)return;quitting=true;if(timer)timer.Stop();hud.update(flow::State::finished,0);if(controller){controller->cancel();controller.reset();}UnregisterHotKey(hwnd,1);Shell_NotifyIconW(NIM_DELETE,&tray);Exit();}
    void renderStatus(){if(!controller||!status)return;auto state=controller->session.state;status.Text(flow::busy(state)||state!=flow::State::idle?controller->message:controller->browser.status);
        status.Foreground(state==flow::State::error?tint(206,90,73):tint(128,128,128));
        if(connectionText){bool ready=controller->browser.connected;bool login=controller->browser.needsLogin;auto color=ready?tint(67,156,109):login?tint(190,117,48):tint(112,142,189);
            connectionText.Text(ready?L"ChatGPT connected":login?L"Sign in required":L"Connecting to ChatGPT");connectionText.Foreground(color);connectionIcon.Foreground(color);connectionIcon.Symbol(ready?Symbol::Accept:login?Symbol::Contact:Symbol::Sync);connectionBadge.Background(ready?tint(67,156,109,28):login?tint(190,117,48,28):tint(112,142,189,28));}
        if(captureText){bool on=controller->microphone.running(),error=FAILED(controller->microphone.error());captureIcon.Symbol(Symbol::Microphone);captureText.Text(error?L"Check microphone":on?L"Microphone on":L"Microphone idle");auto color=error?tint(206,90,73):on?tint(67,156,109):tint(128,128,128);captureIcon.Foreground(color);captureText.Foreground(color);captureBadge.Background(tint(128,128,128,16));}
        if(primaryAction){bool recording=state==flow::State::starting||state==flow::State::recording;primaryAction.Content(box_value(recording?L"Finish dictation":controller->browser.connected?L"Try dictation":L"Connect ChatGPT"));primaryAction.IsEnabled(!busy()||recording);}}
    void copy(const std::wstring& text){
        if(!OpenClipboard(hwnd))return;HGLOBAL memory=GlobalAlloc(GMEM_MOVEABLE,(text.size()+1)*sizeof(wchar_t));
        if(memory){void* p=GlobalLock(memory);if(p){memcpy(p,text.c_str(),(text.size()+1)*sizeof(wchar_t));GlobalUnlock(memory);EmptyClipboard();if(!SetClipboardData(CF_UNICODETEXT,memory))GlobalFree(memory);}else GlobalFree(memory);}CloseClipboard();
    }
    void render(){
        if(!content||!controller||quitting)return;content.Children().Clear();status=nullptr;updateStatus=nullptr;updateAction=nullptr;primaryAction=nullptr;searchBox=nullptr;historyList=nullptr;connectionText=nullptr;captureText=nullptr;
        content.Children().Append(heading(page==L"Home"?L"Dictate, then keep going.":page==L"History"?L"Your history":page==L"Settings"?L"Settings":L"About FlowGPT"));
        connectionBadges();
        status=label(controller->message,14,true);content.Children().Append(status);renderStatus();
        if(page==L"Home"){
            StackPanel instructions;instructions.Spacing(12);instructions.Children().Append(sectionTitle(Symbol::Keyboard,L"Your dictation shortcut"));
            auto shortcut=heading(shortcutText(),22);instructions.Children().Append(shortcut);
            instructions.Children().Append(label(L"Press once to start. Press again to finish.",15,true));content.Children().Append(card(instructions));
            if(!controller->hotkeyReady)content.Children().Append(label(L"This shortcut is unavailable. Choose another in Settings."));
            bool recording=controller->session.state==flow::State::starting||controller->session.state==flow::State::recording;
            primaryAction=button(recording?L"Finish dictation":controller->browser.connected?L"Try dictation":L"Connect ChatGPT",[this]{if(controller->browser.connected||busy())controller->begin(true);else controller->browser.show();},true);primaryAction.IsEnabled(!busy()||recording);content.Children().Append(primaryAction);
            content.Children().Append(label(L"To write in another app, click its text area and use your shortcut. FlowGPT stays near the clock when you close this window.",14,true));
            if(busy())content.Children().Append(button(L"Cancel",[this]{controller->cancel();}));
            if(!startupNotice.empty())content.Children().Append(label(startupNotice,13));
            content.Children().Append(sectionTitle(Symbol::Clock,L"Last dictation"));
            if(controller->store.entries.empty())content.Children().Append(label(L"Your first dictation will appear here.",14,true));
            else{auto text=label(controller->store.entries.front().text,15);text.MaxLines(5);text.TextTrimming(TextTrimming::CharacterEllipsis);text.IsTextSelectionEnabled(true);content.Children().Append(text);
                StackPanel actions;actions.Orientation(Orientation::Horizontal);actions.Spacing(8);actions.Children().Append(button(L"Copy text",[this]{copy(controller->store.entries.front().text);}));actions.Children().Append(button(L"View history",[this]{navigation.SelectedItem(navigation.MenuItems().GetAt(1));}));content.Children().Append(actions);}
        }else if(page==L"History"){
            searchBox=TextBox();searchBox.PlaceholderText(L"Search your dictations");content.Children().Append(searchBox);historyList=StackPanel();historyList.Spacing(12);content.Children().Append(historyList);populateHistory(historyList,L"");
            auto search=searchBox;auto list=historyList;search.TextChanged([this,search,list](auto&&,auto&&){safely([&]{populateHistory(list,std::wstring(search.Text()));});});
            content.Children().Append(button(L"Clear history…",[this]{confirmClear();}));
        }else if(page==L"Settings")settings();else about();
    }
    void addEntry(const flow::Entry& e,StackPanel list){
        Border card;card.CornerRadius({10,10,10,10});card.Padding({16,12,16,12});StackPanel inner;inner.Spacing(10);inner.Children().Append(label(e.date,12,true));
        TextBox text;text.Text(e.text);text.IsReadOnly(true);text.AcceptsReturn(true);text.TextWrapping(TextWrapping::Wrap);text.MinHeight(90);text.MaxHeight(240);ScrollViewer::SetVerticalScrollBarVisibility(text,ScrollBarVisibility::Auto);inner.Children().Append(text);
        StackPanel actions;actions.Orientation(Orientation::Horizontal);actions.Spacing(8);actions.Children().Append(button(L"Copy",[this,e]{copy(e.text);}));
        if(!e.raw.empty()&&e.raw!=e.text)actions.Children().Append(button(L"Copy original",[this,e]{copy(e.raw);}));
        actions.Children().Append(button(L"Delete",[this,e]{controller->store.erase(e.id);render();}));inner.Children().Append(actions);card.Child(inner);list.Children().Append(card);
    }
    void populateHistory(StackPanel list,const std::wstring& query){
        list.Children().Clear();for(const auto& e:controller->store.entries)if(query.empty()||FindNLSStringEx(LOCALE_NAME_INVARIANT,FIND_FROMSTART|NORM_IGNORECASE,e.text.c_str(),int(e.text.size()),query.c_str(),int(query.size()),nullptr,nullptr,nullptr,0)>=0)addEntry(e,list);
        if(!list.Children().Size())list.Children().Append(label(L"No matching dictations.",14,true));
    }
    fire_and_forget confirmClear(){
        try{ContentDialog dialog;dialog.XamlRoot(content.XamlRoot());dialog.Title(box_value(L"Clear history?"));dialog.Content(box_value(L"This deletes the dictations saved on this computer."));dialog.PrimaryButtonText(L"Clear history");dialog.CloseButtonText(L"Cancel");dialog.DefaultButton(ContentDialogButton::Close);
            auto answer=co_await dialog.ShowAsync();if(answer==ContentDialogResult::Primary&&controller&&!quitting){controller->store.persist({});render();}}
        catch(...){recover(E_FAIL);}
    }
    void settings(){
        content.Children().Append(heading(L"Connection",17));content.Children().Append(label(L"Use your own ChatGPT account. Sign in again if your session expires.",14,true));
        auto connect=button(L"Manage connection",[this]{controller->browser.show();});connect.IsEnabled(!busy());content.Children().Append(connect);
        auto reconnect=button(L"Reconnect",[this]{controller->browser.reload();});reconnect.IsEnabled(!busy());content.Children().Append(reconnect);
        content.Children().Append(heading(L"Microphone",17));ComboBox inputs;inputs.HorizontalAlignment(HorizontalAlignment::Stretch);inputs.Items().Append(box_value(L"System default"));
        try{devices=flow::microphones();for(auto& d:devices)inputs.Items().Append(box_value(d.second));}catch(...){devices.clear();}
        int selected=0;auto stored=controller->store.settings.GetNamedString(L"microphone",L"");for(size_t i=0;i<devices.size();++i)if(devices[i].first==stored)selected=int(i)+1;inputs.SelectedIndex(selected);inputs.IsEnabled(!busy());
        inputs.SelectionChanged([this,inputs,options=devices](auto&&,auto&&){safely([&]{int index=inputs.SelectedIndex();if(index<0||busy()||size_t(index)>options.size())return;controller->store.setting(L"microphone",flow::JValue::CreateStringValue(index==0?L"":options[size_t(index-1)].first));});});content.Children().Append(inputs);
        content.Children().Append(button(L"Microphone permissions",[]{ShellExecuteW(nullptr,L"open",L"ms-settings:privacy-microphone",nullptr,nullptr,SW_SHOWNORMAL);}));
        content.Children().Append(heading(L"Shortcut",17));ComboBox shortcut;for(auto s:{L"Ctrl + Alt + Space",L"Ctrl + Alt + D",L"Ctrl + F8",L"Ctrl + Space"})shortcut.Items().Append(box_value(s));shortcut.SelectedIndex(int(hotkeyChoice));shortcut.IsEnabled(!busy());
        shortcut.SelectionChanged([this,shortcut](auto&&,auto&&){safely([&]{if(shortcut.SelectedIndex()<0||busy())return;hotkeyChoice=unsigned(shortcut.SelectedIndex());registerHotkey();controller->store.setting(L"shortcut",flow::JValue::CreateNumberValue(hotkeyChoice));renderStatus();});});content.Children().Append(shortcut);
        content.Children().Append(sectionTitle(Symbol::Play,L"Start with Windows"));
        ToggleSwitch startup;startup.Header(box_value(L"Start FlowGPT in the tray when I sign in"));startup.IsOn(flow::startupEnabled());startup.Toggled([this,startup](auto&&,auto&&){safely([&]{flow::startup(startup.IsOn());startupNotice.clear();});});content.Children().Append(startup);
        content.Children().Append(label(L"Your choice stays saved through updates. If Windows disables startup, enable FlowGPT in Windows startup settings.",13,true));
        content.Children().Append(button(L"Windows startup settings",[]{ShellExecuteW(nullptr,L"open",L"ms-settings:startupapps",nullptr,nullptr,SW_SHOWNORMAL);}));
        content.Children().Append(label(L"Preserves words, repetitions, languages and scripts. The original text stays in History.",13,true));
        content.Children().Append(heading(L"Appearance",17));ComboBox theme;for(auto name:{L"System",L"Light",L"Dark"})theme.Items().Append(box_value(name));auto current=controller->store.settings.GetNamedString(L"appearance",L"System");theme.SelectedIndex(current==L"Light"?1:current==L"Dark"?2:0);
        theme.SelectionChanged([this,theme](auto&&,auto&&){safely([&]{int index=theme.SelectedIndex();if(index<0)return;navigation.RequestedTheme(index==1?ElementTheme::Light:index==2?ElementTheme::Dark:ElementTheme::Default);controller->store.setting(L"appearance",flow::JValue::CreateStringValue(index==1?L"Light":index==2?L"Dark":L"System"));});});content.Children().Append(theme);
    }
    void about(){
        content.Children().Append(heading(L"Version 1.3.5 · Windows preview",18));
        content.Children().Append(label(L"Speak into your ChatGPT connection. Your dictations are saved on this computer.",14,true));
        content.Children().Append(heading(L"Updates",17));updateStatus=label(updates.state().message);content.Children().Append(updateStatus);
        updateAction=button(L"Check for updates",[this]{auto state=updates.state();if(busy())return;if(state.downloaded){if(updates.install(hwnd))quit();}else if(state.available)updates.download();else updates.check();});content.Children().Append(updateAction);renderUpdates();
        content.Children().Append(button(L"Copy diagnostics",[this]{copy(controller->diagnostics());}));
        content.Children().Append(label(L"This preview is unsigned. ChatGPT connection limits and website changes can affect dictation.",13,true));
        content.Children().Append(button(L"Installation help",[]{ShellExecuteW(nullptr,L"open",L"https://github.com/rachitkothadia/FlowGPT#installation",nullptr,nullptr,SW_SHOWNORMAL);}));
    }
    void renderUpdates(){if(!updateStatus||!updateAction)return;auto s=updates.state();updateStatus.Text(s.message);updateAction.Content(box_value(s.downloaded?L"Install update":s.available?L"Download update":L"Check for updates"));updateAction.IsEnabled(!s.busy&&!busy());}
};
}
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int){
    if(std::wstring(GetCommandLineW()).find(L"--insertion-probe")!=std::wstring::npos){winrt::init_apartment(winrt::apartment_type::single_threaded);return flow::insertionProbe(std::wstring(GetCommandLineW()).find(L"--rich")!=std::wstring::npos);}
    if(std::wstring(GetCommandLineW()).find(L"--self-test")!=std::wstring::npos){winrt::init_apartment(winrt::apartment_type::single_threaded);return flow::nativeTests();}
    HANDLE instance=CreateMutexW(nullptr,TRUE,L"Local\\FlowGPT.Windows.Instance");if(GetLastError()==ERROR_ALREADY_EXISTS){HWND existing=FindWindowW(nullptr,L"FlowGPT");if(existing){ShowWindow(existing,SW_RESTORE);SetForegroundWindow(existing);}if(instance)CloseHandle(instance);return 0;}
    smokeLaunch=std::wstring(GetCommandLineW()).find(L"--ui-smoke")!=std::wstring::npos;
    if(smokeLaunch)AddVectoredExceptionHandler(1,crashEvidence);
    try{winrt::init_apartment(winrt::apartment_type::single_threaded);stage(L"Entering Application.Start");winrt::com_ptr<App> app;Application::Start([&app](auto&&){app=winrt::make_self<App>();});}
    catch(const winrt::hresult_error& e){if(smokeLaunch)flow::atomicWrite(std::filesystem::path(flow::exePath()).parent_path()/L"ui-startup-error.txt",std::wstring(e.message()));else MessageBoxW(nullptr,e.message().c_str(),L"FlowGPT could not start",MB_ICONERROR);if(instance)CloseHandle(instance);return 1;}
    catch(...){MessageBoxW(nullptr,L"FlowGPT could not start. Reinstall the complete application.",L"FlowGPT",MB_ICONERROR);if(instance)CloseHandle(instance);return 1;}
    if(instance)CloseHandle(instance);return 0;
}
