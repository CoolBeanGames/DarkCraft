#include "title.hpp"
#include "gamepad.hpp"
#include "world.hpp"

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <string>
#include <vector>
#include <objidl.h>
#include <gdiplus.h>

namespace darkcraft {
namespace {
struct Entry {
    WorldChoice choice;
    std::wstring name,seedLabel;
};
struct Title {
    std::filesystem::path saves;
    HWND window{}, list{}, name{}, seed{}, primary{}, padHint{};
    bool controllerGlyphs=false;
    HFONT heading{}, labels{};
    HBRUSH background = CreateSolidBrush(RGB(19,22,21));
    HBRUSH field = CreateSolidBrush(RGB(31,37,34));
    std::vector<Entry> entries;
    std::optional<WorldChoice> result;
    bool done=false;
    enum Page { home, worlds, create } page = home;
    enum Action { start=100, play, add, remove, back, generate, listId };
    ~Title() {
        if(window && IsWindow(window)) DestroyWindow(window);
        DeleteObject(heading);
        DeleteObject(labels);
        DeleteObject(background);
        DeleteObject(field);
    }
    void refresh() {
        entries.clear();
        for(const auto& item : std::filesystem::directory_iterator(saves)) {
            const auto attributes=GetFileAttributesW(item.path().c_str());
            if(attributes==INVALID_FILE_ATTRIBUTES || !(attributes&FILE_ATTRIBUTE_DIRECTORY) ||
               (attributes&FILE_ATTRIBUTE_REPARSE_POINT)) continue;
            std::ifstream in(item.path()/"world.txt");
            std::string encoding;
            std::uint32_t value;
            if(in>>value>>std::quoted(encoding) && !encoding.empty()) {
                const auto utf8=std::u8string(encoding.begin(), encoding.end());
                std::string seedText;
                in>>std::quoted(seedText);
                std::wstring label=seedText.empty()?std::to_wstring(value):
                    std::filesystem::path(std::u8string(seedText.begin(),seedText.end())).wstring();
                entries.push_back({{item.path(),value},std::filesystem::path(utf8).wstring(),std::move(label)});
            } else if(item.path().filename()==L"overworld-7241") {
                entries.push_back({{item.path(),World::defaultSeed},L"Overworld",L"7241"});
            }
        }
        std::ranges::sort(entries, {}, &Entry::name);
    }
    HWND control(const wchar_t* type, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id=0, DWORD ex=0) {
        const auto child = CreateWindowExW(ex,type,text,WS_VISIBLE|WS_CHILD|style,x,y,w,h,window,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
        SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(labels),TRUE);
        return child;
    }
    void show(Page next) {
        page=next;
        while (auto child=GetWindow(window,GW_CHILD)) DestroyWindow(child);
        const auto label=control(L"STATIC",next==home?L"DARKCRAFT":next==worlds?L"Select a world":L"New world",SS_CENTER,40,68,600,54);
        SendMessageW(label,WM_SETFONT,reinterpret_cast<WPARAM>(heading),TRUE);
        const auto button=[&](const wchar_t* text,int x,int y,int w,int id) {
            return control(L"BUTTON",text,WS_TABSTOP|BS_OWNERDRAW,x,y,w,40,id);
        };
        if(next==home) primary=button(L"Start",218,210,244,start);
        if(next==worlds) {
            refresh();
            list=control(L"LISTBOX",L"",WS_TABSTOP|WS_VSCROLL|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT,70,139,540,210,listId,WS_EX_CLIENTEDGE);
            for(const auto& entry:entries) {
                const auto row=entry.name+L"   (seed "+entry.seedLabel+L")";
                SendMessageW(list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(row.c_str()));
            }
            if(!entries.empty()) SendMessageW(list,LB_SETCURSEL,0,0);
            primary=button(L"Open",70,369,115,play);
            EnableWindow(primary,!entries.empty());
            EnableWindow(button(L"Delete",195,369,115,remove),!entries.empty());
            button(L"New world",320,369,160,add);
            button(L"Back",490,369,120,back);
        }
        if(next==create) {
            control(L"STATIC",L"World name",0,100,151,480,27);
            name=control(L"EDIT",L"",WS_TABSTOP|ES_AUTOHSCROLL,100,181,480,30,0,WS_EX_CLIENTEDGE);
            SendMessageW(name,EM_SETLIMITTEXT,80,0);
            control(L"STATIC",L"Seed (words or a number, blank for random)",0,100,232,480,27);
            seed=control(L"EDIT",L"",WS_TABSTOP|ES_AUTOHSCROLL,100,262,480,30,0,WS_EX_CLIENTEDGE);
            SendMessageW(seed,EM_SETLIMITTEXT,128,0);
            primary=button(L"Create world",100,337,230,generate);
            button(L"Back",350,337,230,back);
        }
        padHint=control(L"STATIC",next==create?L"D-PAD  Move focus     [A]  Create     [B]  Back     Keyboard for text":
            L"D-PAD  Move focus     [A]  Select     [B]  Back",SS_CENTER,38,420,604,25);
        ShowWindow(padHint,controllerGlyphs?SW_SHOW:SW_HIDE);
        InvalidateRect(window,nullptr,TRUE);
        SetFocus(next==create?name:primary);
    }
    std::filesystem::path unused(const std::filesystem::path& root, const std::wstring& prefix) {
        for(unsigned i=1;;++i) {
            auto candidate=root/(prefix+std::to_wstring(i));
            if(!std::filesystem::exists(candidate)) return candidate;
        }
    }
    void command(int id) {
        if(id==start) return show(worlds);
        if(id==add) return show(create);
        if(id==back) return show(page==create?worlds:home);
        if(id==generate) {
            wchar_t nameText[81]{}, seedText[129]{};
            GetWindowTextW(name,nameText,81);
            GetWindowTextW(seed,seedText,129);
            std::wstring title=nameText;
            const auto first=title.find_first_not_of(L" \t");
            if(first==std::wstring::npos) throw std::runtime_error("Enter a world name.");
            title=title.substr(first,title.find_last_not_of(L" \t")-first+1);
            std::uint32_t number=0;
            const std::wstring typedSeed=seedText;
            std::uint64_t numeric=0;
            bool literal=!typedSeed.empty();
            for(wchar_t c:typedSeed) {
                if(c<L'0' || c>L'9') {literal=false;break;}
                numeric=numeric*10+(c-L'0');
                if(numeric>UINT32_MAX) {literal=false;break;}
            }
            if(literal) number=std::uint32_t(numeric);
            else if(!typedSeed.empty()) {
                number=2166136261u;
                for(auto byte:std::filesystem::path(typedSeed).u8string())
                    number=(number^std::uint8_t(byte))*16777619u;
            }
            if(typedSeed.empty()) {
                LARGE_INTEGER time{};
                QueryPerformanceCounter(&time);
                number=std::uint32_t(time.QuadPart ^ (time.QuadPart>>32));
            }
            FILETIME created{};
            GetSystemTimeAsFileTime(&created);
            const auto stamp=(std::uint64_t(created.dwHighDateTime)<<32)|created.dwLowDateTime;
            auto directory=unused(saves,L"world-"+std::to_wstring(stamp)+L"-");
            if(!std::filesystem::create_directory(directory)) throw std::runtime_error("Could not reserve a new world folder.");
            const auto utf8=std::filesystem::path(title).u8string();
            std::ofstream out(directory/"world.txt.tmp");
            const auto seedWords=std::filesystem::path(typedSeed).u8string();
            out<<number<<' '<<std::quoted(std::string(utf8.begin(),utf8.end()))<<' '
               <<std::quoted(std::string(seedWords.begin(),seedWords.end()))<<'\n';
            out.close();
            if(!out) throw std::runtime_error("Could not save the world settings.");
            std::filesystem::rename(directory/"world.txt.tmp",directory/"world.txt");
            result=WorldChoice{directory,std::uint32_t(number)};
            done=true;
            return;
        }
        if(id!=play && id!=remove) return;
        const auto position=SendMessageW(list,LB_GETCURSEL,0,0);
        if(position<0 || std::size_t(position)>=entries.size()) return;
        const auto entry=entries[position];
        if(id==play) {result=entry.choice;done=true;return;}
        const auto question=L"Delete "+entry.name+L"? This moves the save to the Deleted Worlds folder.";
        if(MessageBoxW(window,question.c_str(),L"Delete world",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)!=IDYES) return;
        retire(entry);
        show(worlds);
    }
    void retire(const Entry& entry) {
        WorldLock lock(entry.choice.path);
        const auto deleted=saves.parent_path()/"deleted-worlds";
        std::filesystem::create_directories(deleted);
        std::filesystem::rename(entry.choice.path,unused(deleted,entry.choice.path.filename().wstring()+L"-"));
    }
};

LRESULT CALLBACK titleProc(HWND window,UINT msg,WPARAM w,LPARAM l) {
    if(msg==WM_NCCREATE) {
        const auto data=reinterpret_cast<CREATESTRUCTW*>(l);
        SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(data->lpCreateParams));
    }
    const auto state=reinterpret_cast<Title*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(state) switch(msg) {
    case WM_CLOSE: state->done=true;return 0;
    case WM_ERASEBKGND: {
        RECT rect{}; GetClientRect(window,&rect);
        const auto canvas=reinterpret_cast<HDC>(w);
        FillRect(canvas,&rect,state->background);
        RECT header{40,44,640,116};
        const auto shadow=CreateSolidBrush(RGB(25,31,27));
        FillRect(canvas,&header,shadow);
        DeleteObject(shadow);
        RECT rule{40,119,640,120};
        const auto brass=CreateSolidBrush(RGB(118,98,63));
        FillRect(canvas,&rule,brass);
        RECT lower{40,425,640,426};
        FillRect(canvas,&lower,brass);
        DeleteObject(brass);
        return 1;
    }
    case WM_CTLCOLORSTATIC:
        SetTextColor(reinterpret_cast<HDC>(w),RGB(225,213,187));
        SetBkMode(reinterpret_cast<HDC>(w),TRANSPARENT);
        return reinterpret_cast<LRESULT>(state->background);
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLOREDIT: {
        const auto dc=reinterpret_cast<HDC>(w);
        SetTextColor(dc,RGB(232,224,201));
        SetBkColor(dc,RGB(31,37,34));
        return reinterpret_cast<LRESULT>(state->field);
    }
    case WM_DRAWITEM: {
        const auto button=reinterpret_cast<DRAWITEMSTRUCT*>(l);
        auto area=button->rcItem;
        const bool focus=(button->itemState&ODS_FOCUS)!=0;
        const bool pressed=(button->itemState&ODS_SELECTED)!=0;
        const bool disabled=(button->itemState&ODS_DISABLED)!=0;
        const auto border=CreateSolidBrush(focus?RGB(193,159,99):RGB(87,84,65));
        const auto fill=CreateSolidBrush(disabled?RGB(32,34,30):pressed?RGB(84,70,43):
                                         focus?RGB(58,54,40):RGB(36,42,37));
        FrameRect(button->hDC,&area,border);
        InflateRect(&area,-1,-1);
        FillRect(button->hDC,&area,fill);
        DeleteObject(border);
        DeleteObject(fill);
        wchar_t caption[64]{};
        GetWindowTextW(button->hwndItem,caption,64);
        const auto old=SelectObject(button->hDC,state->labels);
        SetBkMode(button->hDC,TRANSPARENT);
        SetTextColor(button->hDC,disabled?RGB(105,106,95):RGB(235,219,183));
        DrawTextW(button->hDC,caption,-1,&area,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
        SelectObject(button->hDC,old);
        return TRUE;
    }
    case WM_COMMAND:
        try {
            const auto id=LOWORD(w);
            if(id==Title::listId && HIWORD(w)==LBN_DBLCLK) state->command(Title::play);
            else if(id>=Title::start && id<Title::listId) state->command(id);
        } catch(const std::exception& error) {
            MessageBoxA(window,error.what(),"World selection",MB_OK|MB_ICONERROR);
        }
        return 0;
    }
    return DefWindowProcW(window,msg,w,l);
}
void snapshot(HWND window,const std::filesystem::path& path) {
    RECT size{};
    GetClientRect(window,&size);
    const auto dc=GetDC(window);
    const auto memory=CreateCompatibleDC(dc);
    const auto bitmap=CreateCompatibleBitmap(dc,size.right,size.bottom);
    const auto previous=SelectObject(memory,bitmap);
    const bool copied=PrintWindow(window,memory,PW_CLIENTONLY)!=FALSE;
    SelectObject(memory,previous);
    DeleteDC(memory);
    ReleaseDC(window,dc);
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token=0;
    bool saved=false;
    if(copied && Gdiplus::GdiplusStartup(&token,&input,nullptr)==Gdiplus::Ok) {
        {
            Gdiplus::Bitmap image(bitmap,nullptr);
            const CLSID png{0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
            saved=image.Save(path.c_str(),&png)==Gdiplus::Ok;
        }
        Gdiplus::GdiplusShutdown(token);
    }
    DeleteObject(bitmap);
    if(!saved) throw std::runtime_error("Could not capture the title screen.");
}
}

WorldLock::WorldLock(const std::filesystem::path& world) {
    std::filesystem::create_directories(world.parent_path());
    const auto path=world.parent_path()/(world.filename().wstring()+L".lock");
    handle_=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(handle_==INVALID_HANDLE_VALUE)
        throw std::runtime_error("Close the other game session for this world first.");
}
WorldLock::~WorldLock() { CloseHandle(handle_); }

std::optional<WorldChoice> chooseWorld(HINSTANCE instance,const std::filesystem::path& saves,
                                       const std::filesystem::path& capture) {
    Title state;
    state.saves=saves;
    std::filesystem::create_directories(saves);
    WNDCLASSW type{};
    type.lpfnWndProc=titleProc;
    type.hInstance=instance;
    type.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    type.lpszClassName=L"DarkCraftTitle";
    if(!RegisterClassW(&type) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)
        throw std::runtime_error("Could not register the title screen.");
    constexpr DWORD style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
    RECT bounds{0,0,680,460};
    AdjustWindowRect(&bounds,style,FALSE);
    state.window=CreateWindowExW(WS_EX_CONTROLPARENT,type.lpszClassName,L"DarkCraft",style,
        CW_USEDEFAULT,CW_USEDEFAULT,bounds.right-bounds.left,bounds.bottom-bounds.top,
        nullptr,nullptr,instance,&state);
    if(!state.window) throw std::runtime_error("Could not open the title screen.");
    state.heading=CreateFontW(-40,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,0,0,L"Georgia");
    state.labels=CreateFontW(-19,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,0,0,L"Segoe UI");
    ShowWindow(state.window,SW_SHOW);
    state.show(Title::home);
    if(!capture.empty()) {
        std::filesystem::create_directories(capture);
        snapshot(state.window,capture/"title.png");
        state.command(Title::start);
        state.command(Title::add);
        snapshot(state.window,capture/"new-world.png");
        SetWindowTextW(state.name,L"Benchmark Hollow");
        SetWindowTextW(state.seed,L"2026");
        state.command(Title::generate);
        const auto created=*state.result;
        state.show(Title::worlds);
        snapshot(state.window,capture/"world-list.png");
        const auto selected=std::ranges::find_if(state.entries,[&](const Entry& e){return e.choice.path==created.path;});
        if(selected==state.entries.end() || selected->choice.seed!=2026 || selected->name!=L"Benchmark Hollow")
            throw std::runtime_error("New world metadata failed to reload.");
        state.retire(*selected);
        state.refresh();
        if(std::ranges::any_of(state.entries,[&](const Entry& e){return e.choice.path==created.path;}))
            throw std::runtime_error("Deleted world remains visible.");
        return std::nullopt;
    }
    const auto accept=[&] {
        const auto action=GetDlgCtrlID(GetFocus());
        SendMessageW(state.window,WM_COMMAND,
            action>=Title::start && action<Title::listId ? action : GetDlgCtrlID(state.primary),0);
    };
    const auto back=[&] {
        if(state.page==Title::home) state.done=true;
        else SendMessageW(state.window,WM_COMMAND,Title::back,0);
    };
    Gamepad gamepad;
    constexpr UINT_PTR gamepadTimer=1;
    SetTimer(state.window,gamepadTimer,16,nullptr);
    MSG message{};
    while(!state.done && GetMessageW(&message,nullptr,0,0)>0) {
        if(message.message==WM_TIMER && message.hwnd==state.window && message.wParam==gamepadTimer) {
            const auto pad=gamepad.poll(GetForegroundWindow()==state.window);
            if(pad.connected && pad.buttons!=pad.prior && !state.controllerGlyphs) {
                state.controllerGlyphs=true;ShowWindow(state.padHint,SW_SHOW);
            }
            if(pad.pressed(padB)) back();
            else if(pad.pressed(padA) || pad.pressed(padStart)) accept();
            else if(pad.pressed(padLeft) || pad.pressed(padRight) || pad.pressed(padUp) || pad.pressed(padDown)) {
                const auto focus=GetFocus();
                if(state.page==Title::worlds && focus==state.list && (pad.pressed(padDown) || pad.pressed(padUp))) {
                    const auto key=pad.pressed(padUp)?VK_UP:VK_DOWN;
                    SendMessageW(focus,WM_KEYDOWN,key,0);
                } else if(const auto next=GetNextDlgTabItem(state.window,focus,pad.pressed(padLeft)||pad.pressed(padUp))) {
                    SetFocus(next);
                }
            }
        } else if(message.message==WM_KEYDOWN && message.wParam==VK_RETURN) {
            state.controllerGlyphs=false;ShowWindow(state.padHint,SW_HIDE);
            accept();
        }
        else if(message.message==WM_KEYDOWN && message.wParam==VK_ESCAPE) back();
        else {
            if(state.controllerGlyphs && (message.message==WM_MOUSEMOVE || message.message==WM_LBUTTONDOWN ||
                                          message.message==WM_KEYDOWN)) {
                state.controllerGlyphs=false;ShowWindow(state.padHint,SW_HIDE);
            }
            if(IsDialogMessageW(state.window,&message)) continue;
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    KillTimer(state.window,gamepadTimer);
    return state.result;
}
}
