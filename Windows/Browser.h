#pragma once
#include "Platform.h"
#include <WebView2.h>
#include <WebView2EnvironmentOptions.h>
#include <map>

namespace flow {
class Browser {
    struct Lifetime { bool alive=true;unsigned generation=0; };
    std::shared_ptr<Lifetime> lifetime_=std::make_shared<Lifetime>();
    struct Pending { double deadline; std::function<void(Json)> callback; };
    ComPtr<ICoreWebView2Environment> environment_;
    ComPtr<ICoreWebView2Controller> controller_;
    ComPtr<ICoreWebView2> web_;
    std::map<int,Pending> pending_;
    int next_=1;
    HWND window_{}, pageLabel_{}, reloadButton_{};
    UINT64 navigationId_=0;
    bool loadingPage_=true;
    enum { ReloadButtonId = 101 };
    std::filesystem::path profile_;
    bool shown_=false,fixture_=false,initialized_=false;
    static bool trusted(const std::wstring& source) {
        try { auto uri=winrt::Windows::Foundation::Uri(source); return uri.SchemeName()==L"https" && uri.Host()==L"chatgpt.com"; } catch(...) { return false; }
    }
    static LRESULT CALLBACK procedure(HWND hwnd,UINT message,WPARAM w,LPARAM l) {
        auto self=reinterpret_cast<Browser*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if(self && message==WM_COMMAND && LOWORD(w)==ReloadButtonId && HIWORD(w)==BN_CLICKED && reinterpret_cast<HWND>(l)==self->reloadButton_){
            self->retryFromWindow();
            return 0;
        }
        if(self && message==WM_CLOSE){self->hide();return 0;}
        if(self && message==WM_SIZE){self->resize();return 0;}
        return DefWindowProcW(hwnd,message,w,l);
    }
    void showPageStatus(const wchar_t* message, bool loading=false) {
        loadingPage_=loading;
        if (pageLabel_) SetWindowTextW(pageLabel_,message);
    }
    void retryFromWindow() noexcept {
        if (active) return;
        if (hasDraft) {
            showPageStatus(L"A ChatGPT draft is present. Clear it before reloading.");
            return;
        }
        try {
            needsLogin=false; // Explicit retry, including a failed sign-in page.
            reload();
        } catch (...) {
            showPageStatus(L"ChatGPT could not restart. Check the connection and try Reload.");
        }
    }
    void loadPage() {
        if(fixture_){ComPtr<ICoreWebView2_3> v3;if(SUCCEEDED(web_.As(&v3))){auto folder=std::filesystem::path(exePath()).parent_path()/L"Bridge";v3->SetVirtualHostNameToFolderMapping(L"chatgpt.com",folder.c_str(),COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY_CORS);web_->Navigate(L"https://chatgpt.com/fixture.html");}}
        else web_->Navigate(L"https://chatgpt.com/");
    }
    void loadWithoutStaleMicrophoneDecision() {
        // Older versions accidentally saved temporary inactive denials. Only
        // reset this website decision; Windows' microphone consent is untouched.
        ComPtr<ICoreWebView2_13> v13;ComPtr<ICoreWebView2Profile> profile;ComPtr<ICoreWebView2Profile4> permissions;
        if(SUCCEEDED(web_.As(&v13))&&SUCCEEDED(v13->get_Profile(&profile))&&profile&&SUCCEEDED(profile.As(&permissions))){
            auto guard=lifetime_;unsigned generation=guard->generation;
            HRESULT hr=permissions->SetPermissionState(COREWEBVIEW2_PERMISSION_KIND_MICROPHONE,L"https://chatgpt.com",COREWEBVIEW2_PERMISSION_STATE_DEFAULT,
                Microsoft::WRL::Callback<ICoreWebView2SetPermissionStateCompletedHandler>([this,guard,generation](HRESULT result)->HRESULT {
                    if(!guard->alive||generation!=guard->generation)return S_OK;
                    microphoneDecisionReset=SUCCEEDED(result);loadPage();return S_OK;
                }).Get());
            if(SUCCEEDED(hr))return;
        }
        loadPage();
    }
    void resize() {
        RECT area{};
        GetClientRect(window_,&area);
        const auto scale=[dpi=GetDpiForWindow(window_)](int size){return MulDiv(size,dpi,96);};
        const LONG gap=scale(12), bar=scale(44), buttonWidth=scale(84);
        const LONG buttonX=std::max(gap,area.right-buttonWidth-gap);
        MoveWindow(pageLabel_,gap,0,std::max(0L,buttonX-2*gap),bar,TRUE);
        MoveWindow(reloadButton_,buttonX,scale(7),buttonWidth,scale(30),TRUE);
        if (controller_) {
            area.top=std::min(area.bottom,bar);
            controller_->put_Bounds(area);
        }
    }
public:
    bool connected=false, needsLogin=false, hasDraft=false, active=false, microphoneDecisionReset=false;
    std::wstring status=L"Connecting to ChatGPT…";
    double loadedAt=now();
    std::function<void()> interrupted;
    std::function<void(long)> failed;
    void invoke(std::function<void(Json)> fn,Json value)noexcept{
        try{fn(value);}catch(const winrt::hresult_error& e){try{if(failed)failed(e.code().value);}catch(...){}}catch(...){try{if(failed)failed(E_FAIL);}catch(...){}}
    }
    static Json error(const std::wstring& message){Json v;v.Insert(L"error",JValue::CreateStringValue(message));return v;}
    explicit Browser(std::filesystem::path profile = dataPath()/L"WebView2", bool fixture=false): profile_(std::move(profile)),fixture_(fixture){}
    ~Browser(){lifetime_->alive=false;close();if(window_)DestroyWindow(window_);}
    bool visible() const{return shown_;}
    bool connectionControlsVisible() const {
        return IsWindowVisible(pageLabel_) && IsWindowVisible(reloadButton_);
    }
    void simulateConnectionFailureForFixture() {
        if (!fixture_) return;
        initialized_=false;
        connected=false;
        showPageStatus(L"ChatGPT could not load. Try Reload.");
    }
    void retryConnectionForFixture() {
        if (fixture_) SendMessageW(window_,WM_COMMAND,MAKEWPARAM(ReloadButtonId,BN_CLICKED),reinterpret_cast<LPARAM>(reloadButton_));
    }
    bool ready() const{return initialized_ && web_;}
    void show(){shown_=true;SetLayeredWindowAttributes(window_,0,255,LWA_ALPHA);ShowWindow(window_,SW_SHOW);SetForegroundWindow(window_);}
    void hide(){shown_=false;SetLayeredWindowAttributes(window_,0,1,LWA_ALPHA);ShowWindow(window_,SW_SHOWNOACTIVATE);SetWindowPos(window_,HWND_BOTTOM,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);}
    void failPending(const std::wstring& message){auto pending=std::move(pending_);pending_.clear();if(lifetime_->alive)for(auto& p:pending)invoke(std::move(p.second.callback),error(message));}
    void close(){++lifetime_->generation;initialized_=false;connected=false;failPending(L"Browser connection closed");if(controller_)controller_->Close();web_.Reset();controller_.Reset();environment_.Reset();}
    void reload(){if(active||hasDraft||needsLogin)return;close();init();}
    void init(){
        auto guard=lifetime_;unsigned generation=++guard->generation;
        initialized_=false;connected=false;microphoneDecisionReset=false;loadedAt=now();navigationId_=0;
        if(!window_){WNDCLASSW c{};c.lpfnWndProc=procedure;c.hInstance=GetModuleHandleW(nullptr);c.lpszClassName=L"FlowGPTBrowserHost";c.hCursor=LoadCursorW(nullptr,IDC_ARROW);c.hbrBackground=GetSysColorBrush(COLOR_WINDOW);RegisterClassW(&c);
            window_=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_LAYERED,c.lpszClassName,L"FlowGPT · ChatGPT connection",WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,960,740,nullptr,nullptr,c.hInstance,nullptr);if(!window_)throw std::runtime_error("ChatGPT window could not be created");
            SetWindowLongPtrW(window_,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(this));
            pageLabel_=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|WS_VISIBLE|SS_CENTERIMAGE|SS_ENDELLIPSIS,0,0,0,0,window_,nullptr,c.hInstance,nullptr);
            reloadButton_=CreateWindowExW(0,L"BUTTON",L"Reload",WS_CHILD|WS_VISIBLE|WS_TABSTOP,0,0,0,0,window_,reinterpret_cast<HMENU>(static_cast<INT_PTR>(ReloadButtonId)),c.hInstance,nullptr);
            SendMessageW(pageLabel_,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
            SendMessageW(reloadButton_,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
            resize();
            hide();
        }
        status=L"Connecting to ChatGPT…";
        showPageStatus(L"Loading ChatGPT…",true);
        std::filesystem::create_directories(profile_);
        auto options=Microsoft::WRL::Make<CoreWebView2EnvironmentOptions>();
        // The explicit native shortcut starts audio in a background page. Browser
        // autoplay policy otherwise leaves AudioContext.resume() awaiting a DOM gesture.
        options->put_AdditionalBrowserArguments(L"--autoplay-policy=no-user-gesture-required");
        HRESULT hr=CreateCoreWebView2EnvironmentWithOptions(nullptr,profile_.c_str(),options.Get(),Microsoft::WRL::Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>([this,guard,generation](HRESULT result,ICoreWebView2Environment* env)->HRESULT{
            if(!guard->alive||generation!=guard->generation)return S_OK;
            if(FAILED(result)||!env){status=L"WebView2 runtime unavailable. Install Microsoft Edge WebView2 Runtime.";showPageStatus(status.c_str());return S_OK;}environment_=env;
            HRESULT createResult=env->CreateCoreWebView2Controller(window_,Microsoft::WRL::Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>([this,guard,generation](HRESULT created,ICoreWebView2Controller* controller)->HRESULT{
                if(!guard->alive||generation!=guard->generation){if(controller)controller->Close();return S_OK;}
                if(FAILED(created)||!controller){status=L"ChatGPT browser could not initialize. Try Reload.";showPageStatus(status.c_str());return S_OK;}controller_=controller;if(FAILED(controller_->get_CoreWebView2(&web_))||!web_){status=L"ChatGPT browser unavailable. Try Reload.";showPageStatus(status.c_str());return S_OK;}resize();
                EventRegistrationToken token{};
                web_->add_WebMessageReceived(Microsoft::WRL::Callback<ICoreWebView2WebMessageReceivedEventHandler>([this,guard,generation](ICoreWebView2*,ICoreWebView2WebMessageReceivedEventArgs* args)->HRESULT{
                    if(!guard->alive||generation!=guard->generation)return S_OK;
                    LPWSTR source{},raw{};args->get_Source(&source);args->get_WebMessageAsJson(&raw);
                    bool valid=source&&trusted(source);std::wstring payload=raw?raw:L"";CoTaskMemFree(source);CoTaskMemFree(raw);if(!valid)return S_OK;
                    try{auto j=Json::Parse(payload);if(j.GetNamedString(L"type",L"")!=L"flow-response")return S_OK;int id=int(j.GetNamedNumber(L"id",0));auto it=pending_.find(id);if(it!=pending_.end()){auto value=j.GetNamedObject(L"result");auto fn=std::move(it->second.callback);pending_.erase(it);invoke(std::move(fn),value);}}catch(...){/* Malformed messages never cause insertion. */}return S_OK;
                }).Get(),&token);
                web_->add_NavigationStarting(Microsoft::WRL::Callback<ICoreWebView2NavigationStartingEventHandler>([this,guard,generation](ICoreWebView2*,ICoreWebView2NavigationStartingEventArgs* args)->HRESULT{if(!guard->alive||generation!=guard->generation)return S_OK;LPWSTR uri{};args->get_Uri(&uri);args->get_NavigationId(&navigationId_);needsLogin=uri&&!trusted(uri);CoTaskMemFree(uri);showPageStatus(L"Loading ChatGPT…",true);initialized_=false;connected=false;loadedAt=now();failPending(L"Browser navigated");return S_OK;}).Get(),&token);
                web_->add_NavigationCompleted(Microsoft::WRL::Callback<ICoreWebView2NavigationCompletedEventHandler>([this,guard,generation](ICoreWebView2*,ICoreWebView2NavigationCompletedEventArgs* args)->HRESULT{if(!guard->alive||generation!=guard->generation)return S_OK;UINT64 id{};args->get_NavigationId(&id);if(id!=navigationId_)return S_OK;BOOL success{};args->get_IsSuccess(&success);initialized_=success;status=success?L"Checking ChatGPT connection…":L"ChatGPT could not load. Try Reload.";showPageStatus(success?L"ChatGPT":status.c_str());return S_OK;}).Get(),&token);
                web_->add_ProcessFailed(Microsoft::WRL::Callback<ICoreWebView2ProcessFailedEventHandler>([this,guard,generation](ICoreWebView2*,ICoreWebView2ProcessFailedEventArgs*)->HRESULT{if(!guard->alive||generation!=guard->generation)return S_OK;initialized_=false;connected=false;status=L"ChatGPT browser stopped. Try Reload.";showPageStatus(status.c_str());failPending(status);if(interrupted)interrupted();return S_OK;}).Get(),&token);
                web_->add_PermissionRequested(Microsoft::WRL::Callback<ICoreWebView2PermissionRequestedEventHandler>([this,guard,generation](ICoreWebView2*,ICoreWebView2PermissionRequestedEventArgs* args)->HRESULT{if(!guard->alive||generation!=guard->generation)return S_OK;COREWEBVIEW2_PERMISSION_KIND kind{};args->get_PermissionKind(&kind);LPWSTR uri{};args->get_Uri(&uri);bool origin=uri&&trusted(uri);CoTaskMemFree(uri);if(kind==COREWEBVIEW2_PERMISSION_KIND_MICROPHONE){
                    ComPtr<ICoreWebView2PermissionRequestedEventArgs3> persistence;
                    if(SUCCEEDED(args->QueryInterface(IID_PPV_ARGS(&persistence))))persistence->put_SavesInProfile(FALSE);
                    args->put_State(active&&origin?COREWEBVIEW2_PERMISSION_STATE_ALLOW:COREWEBVIEW2_PERMISSION_STATE_DENY);
                }return S_OK;}).Get(),&token);
                web_->add_NewWindowRequested(Microsoft::WRL::Callback<ICoreWebView2NewWindowRequestedEventHandler>([this,guard,generation](ICoreWebView2*,ICoreWebView2NewWindowRequestedEventArgs* args)->HRESULT{if(!guard->alive||generation!=guard->generation)return S_OK;LPWSTR uri{};args->get_Uri(&uri);if(uri){web_->Navigate(uri);CoTaskMemFree(uri);}args->put_Handled(TRUE);return S_OK;}).Get(),&token);
                try{auto base=std::filesystem::path(exePath()).parent_path()/L"Bridge";auto script=read(base/L"audio.js")+L"\n"+read(base/L"driver.js");
                    web_->AddScriptToExecuteOnDocumentCreated(script.c_str(),Microsoft::WRL::Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>([this,guard,generation](HRESULT injected,LPCWSTR)->HRESULT{
                        if(!guard->alive||generation!=guard->generation)return S_OK;
                        if(FAILED(injected)){status=L"Audio bridge could not load. Try Reload.";showPageStatus(status.c_str());return S_OK;}
                        loadWithoutStaleMicrophoneDecision();return S_OK;
                    }).Get());
                }catch(...){status=L"Browser bridge files missing. Reinstall FlowGPT.";showPageStatus(status.c_str());}if(shown_)show();else hide();return S_OK;
            }).Get());
            if(FAILED(createResult)) {
                status=L"ChatGPT browser could not start. Try Reload.";
                showPageStatus(status.c_str());
            }
            return S_OK;
        }).Get());
        if(FAILED(hr)) {
            status=L"WebView2 could not start. Check the installed runtime.";
            showPageStatus(status.c_str());
        }
    }
    void call(const std::wstring& action,std::function<void(Json)> fn,const std::wstring& expected=L"") {
        if(!ready()){invoke(std::move(fn),error(L"Waiting for the browser"));return;}
        LPWSTR source{};web_->get_Source(&source);bool origin=source&&trusted(source);CoTaskMemFree(source);if(!origin){invoke(std::move(fn),error(L"Finish signing in to ChatGPT"));return;}
        int id=next_++;Json request;request.Insert(L"type",JValue::CreateStringValue(L"flow-request"));request.Insert(L"id",JValue::CreateNumberValue(id));request.Insert(L"action",JValue::CreateStringValue(action));request.Insert(L"expected",JValue::CreateStringValue(expected));
        pending_.emplace(id,Pending{now()+8,std::move(fn)});HRESULT hr=web_->PostWebMessageAsJson(request.Stringify().c_str());if(FAILED(hr)){auto it=pending_.find(id);if(it!=pending_.end()){auto cb=std::move(it->second.callback);pending_.erase(it);invoke(std::move(cb),error(L"Browser message could not be delivered"));}}
    }
    void tick(){
        if(reloadButton_)EnableWindow(reloadButton_,!active);
        if(loadingPage_ && now()-loadedAt>25)showPageStatus(L"ChatGPT is taking too long. Try Reload.");
        std::vector<int> expired;for(auto& p:pending_)if(now()>p.second.deadline)expired.push_back(p.first);for(int id:expired){auto it=pending_.find(id);if(it==pending_.end())continue;auto fn=std::move(it->second.callback);pending_.erase(it);invoke(std::move(fn),error(L"Browser response timed out"));}}
};
}
