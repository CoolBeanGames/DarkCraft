#include "bugs.hpp"
#include "render.hpp"

#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <locale>

namespace darkcraft {
namespace {
struct NoteDialog {
    HWND edit{};
    bool finished=false, saved=false;
};
LRESULT CALLBACK noteProc(HWND window,UINT message,WPARAM w,LPARAM l) {
    if(message==WM_NCCREATE) {
        const auto create=reinterpret_cast<const CREATESTRUCTW*>(l);
        SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    const auto dialog=reinterpret_cast<NoteDialog*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(dialog && (message==WM_CLOSE || (message==WM_COMMAND && (LOWORD(w)==IDOK || LOWORD(w)==IDCANCEL)))) {
        dialog->saved=message==WM_COMMAND && LOWORD(w)==IDOK;
        dialog->finished=true;
        return 0;
    }
    return DefWindowProcW(window,message,w,l);
}

std::optional<std::string> askForNote(HWND owner) {
    const auto instance=GetModuleHandleW(nullptr);
    WNDCLASSW type{};
    type.lpfnWndProc=noteProc;
    type.hInstance=instance;
    type.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    type.hbrBackground=GetSysColorBrush(COLOR_WINDOW);
    type.lpszClassName=L"DarkCraftBugNote";
    if(!RegisterClassW(&type) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) return std::nullopt;
    NoteDialog dialog;
    RECT outer{}, bounds{0,0,500,300};
    GetWindowRect(owner,&outer);
    constexpr DWORD style=WS_POPUP|WS_CAPTION|WS_SYSMENU;
    AdjustWindowRect(&bounds,style,FALSE);
    const auto window=CreateWindowExW(WS_EX_DLGMODALFRAME|WS_EX_CONTROLPARENT,
        type.lpszClassName,L"Report an issue",style,(outer.left+outer.right-500)/2,
        (outer.top+outer.bottom-300)/2,bounds.right-bounds.left,bounds.bottom-bounds.top,
        owner,nullptr,instance,&dialog);
    if(!window) return std::nullopt;
    const auto control=[&](const wchar_t* name,const wchar_t* text,DWORD flags,int x,int y,int width,
                           int height,int id=0,DWORD ex=0) {
        const auto child=CreateWindowExW(ex,name,text,WS_CHILD|WS_VISIBLE|flags,x,y,width,height,window,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),instance,nullptr);
        SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),FALSE);
        return child;
    };
    control(L"STATIC",L"What happened? The report includes the captured game screenshot.",0,20,20,460,24);
    dialog.edit=control(L"EDIT",L"",WS_TABSTOP|WS_VSCROLL|ES_MULTILINE|ES_WANTRETURN|ES_AUTOVSCROLL,
                        20,50,460,184,101,WS_EX_CLIENTEDGE);
    SendMessageW(dialog.edit,EM_SETLIMITTEXT,3500,0);
    control(L"BUTTON",L"Save report",WS_TABSTOP|BS_DEFPUSHBUTTON,252,250,110,34,IDOK);
    control(L"BUTTON",L"Skip note",WS_TABSTOP,370,250,110,34,IDCANCEL);
    EnableWindow(owner,FALSE);
    ShowWindow(window,SW_SHOW);
    SetFocus(dialog.edit);
    MSG message{};
    while(!dialog.finished) {
        const auto next=GetMessageW(&message,nullptr,0,0);
        if(next<=0) {
            if(next==0) PostQuitMessage(int(message.wParam));
            break;
        }
        if(message.message==WM_KEYDOWN && message.wParam==VK_ESCAPE) {
            dialog.finished=true;
            break;
        }
        if(!IsDialogMessageW(window,&message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    std::optional<std::string> note;
    if(dialog.saved) {
        std::wstring value(std::size_t(GetWindowTextLengthW(dialog.edit))+1,L'\0');
        value.resize(GetWindowTextW(dialog.edit,value.data(),int(value.size())));
        const auto encoded=std::filesystem::path(value).u8string();
        note=std::string(encoded.begin(),encoded.end());
    }
    EnableWindow(owner,TRUE);
    DestroyWindow(window);
    SetActiveWindow(owner);
    return note;
}

std::string escapeJson(const std::string& value) {
    constexpr char hex[]="0123456789abcdef";
    std::string result;
    for(const unsigned char byte:value) {
        if(byte=='"' || byte=='\\') {
            result+='\\';
            result+=char(byte);
        } else if(byte<32) {
            result+="\\u00";
            result+=hex[byte>>4];
            result+=hex[byte&15];
        } else result+=char(byte);
    }
    return result;
}
}

std::string captureBug(const BugContext& context, const std::filesystem::path& root, HWND owner) {
    namespace fs = std::filesystem;
    try {
        const auto now = std::chrono::system_clock::now();
        const auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
        const auto seconds = std::chrono::system_clock::to_time_t(now);
        std::tm utc{};
        gmtime_s(&utc, &seconds);

        fs::create_directories(root);
        unsigned sequence = 0;
        fs::path directory;
        std::string id;
        do {
            id = std::to_string(millis) + "-" + std::to_string(sequence++);
            directory = root / id;
        } while (!fs::create_directory(directory));

        const bool captured = saveFrame(directory / "screenshot.png", context.width, context.height);
        const auto note=owner ? askForNote(owner) : std::optional<std::string>{"Automated F1 capture"};
        std::ofstream report(directory / "report.tmp");
        report.imbue(std::locale::classic());
        report << "{\n  \"schema\": 1,\n  \"id\": \"" << id
               << "\",\n  \"utc\": \"" << std::put_time(&utc, "%Y-%m-%dT%H:%M:%SZ")
               << "\",\n  \"build\": \"" << DARKCRAFT_BUILD << "\",\n  \"seed\": " << context.seed
               << ",\n  \"world\": \"" << context.worldId
               << "\",\n  \"status\": \"new\",\n  \"severity\": null,"
               << "\n  \"position\": [" << context.feet.x << ", " << context.feet.y << ", " << context.feet.z
               << "],\n  \"yaw\": " << context.yaw << ",\n  \"pitch\": " << context.pitch
               << ",\n  \"width\": " << context.width << ",\n  \"height\": " << context.height
               << ",\n  \"fps\": " << context.fps << ",\n  \"frame_ms\": " << context.frameMs
               << ",\n  \"screenshot\": " << (captured ? "\"screenshot.png\"" : "null")
               << ",\n  \"description\": \"" << escapeJson(note.value_or("")) << "\""
               << ",\n  \"reproduction\": [],\n  \"investigation\": null,\n  \"fix\": null,\n  \"verification\": null\n}\n";
        report.close();
        if (!report) return "Could not write bug report";
        fs::rename(directory / "report.tmp", directory / "report.json");
        return captured ? "Bug " + id + " captured" : "Bug " + id + " saved | PNG failed";
    } catch (const fs::filesystem_error&) {
        return "Could not save bug report";
    }
}
}
