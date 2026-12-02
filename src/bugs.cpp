#include "bugs.hpp"
#include "render.hpp"
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>

#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <locale>

namespace darkcraft {
namespace {
struct NoteDialog {
    HWND edit{}, label{};
    Gdiplus::Bitmap* image=nullptr;
    std::vector<std::vector<Gdiplus::PointF>> strokes;
    std::vector<std::pair<Gdiplus::PointF,std::wstring>> labels;
    bool text=false, drawing=false;
    Gdiplus::RectF preview{20,44,720,340};
    bool finished=false, saved=false, append=false;
};
void paintAnnotations(Gdiplus::Graphics& canvas,const NoteDialog& dialog,Gdiplus::RectF box) {
    auto at=[&](Gdiplus::PointF p){return Gdiplus::PointF(box.X+p.X*box.Width,box.Y+p.Y*box.Height);};
    Gdiplus::Pen pen(Gdiplus::Color(255,246,74,54),std::max(3.f,box.Width/260.f));
    Gdiplus::SolidBrush brush(Gdiplus::Color(255,255,230,120));
    Gdiplus::SolidBrush shadow(Gdiplus::Color(225,20,18,16));
    Gdiplus::Font font(L"Segoe UI",std::max(16.f,box.Width/42.f),Gdiplus::FontStyleBold,Gdiplus::UnitPixel);
    for(const auto& stroke:dialog.strokes) {
        if(stroke.size()==1) {
            const auto p=at(stroke.front());
            canvas.DrawLine(&pen,p,Gdiplus::PointF(p.X+1,p.Y+1));
        }
        for(std::size_t i=1;i<stroke.size();++i) canvas.DrawLine(&pen,at(stroke[i-1]),at(stroke[i]));
    }
    for(const auto& [position,label]:dialog.labels) {
        auto p=at(position);
        canvas.DrawString(label.c_str(),-1,&font,Gdiplus::PointF(p.X+2,p.Y+2),&shadow);
        canvas.DrawString(label.c_str(),-1,&font,p,&brush);
    }
}
LRESULT CALLBACK noteProc(HWND window,UINT message,WPARAM w,LPARAM l) {
    if(message==WM_NCCREATE) {
        const auto create=reinterpret_cast<const CREATESTRUCTW*>(l);
        SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    const auto dialog=reinterpret_cast<NoteDialog*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(dialog && dialog->image) {
        const float x=float(GET_X_LPARAM(l)),y=float(GET_Y_LPARAM(l));
        const auto p=Gdiplus::PointF((x-dialog->preview.X)/dialog->preview.Width,
                                    (y-dialog->preview.Y)/dialog->preview.Height);
        if(message==WM_PAINT) {
            PAINTSTRUCT paint{};
            const auto dc=BeginPaint(window,&paint);
            {
                Gdiplus::Graphics canvas(dc);
                canvas.DrawImage(dialog->image,dialog->preview);
                paintAnnotations(canvas,*dialog,dialog->preview);
            }
            EndPaint(window,&paint);
            return 0;
        }
        if(message==WM_COMMAND && LOWORD(w)>=104 && LOWORD(w)<=106) {
            if(LOWORD(w)==106) {dialog->strokes.clear();dialog->labels.clear();InvalidateRect(window,nullptr,FALSE);}
            else dialog->text=LOWORD(w)==105;
            return 0;
        }
        if(message==WM_LBUTTONDOWN && p.X>=0 && p.Y>=0 && p.X<=1 && p.Y<=1) {
            if(dialog->text) {
                wchar_t value[101]{};
                if(GetWindowTextW(dialog->label,value,101)>0 && dialog->labels.size()<64)
                    dialog->labels.emplace_back(p,value);
            } else if(dialog->strokes.size()<128) {
                dialog->strokes.push_back({p});dialog->drawing=true;SetCapture(window);
            }
            InvalidateRect(window,nullptr,FALSE);
            return 0;
        }
        if(message==WM_MOUSEMOVE && dialog->drawing) {
            auto& line=dialog->strokes.back();
            if(line.size()<2048) line.emplace_back(std::clamp(p.X,0.f,1.f),std::clamp(p.Y,0.f,1.f));
            InvalidateRect(window,nullptr,FALSE);
            return 0;
        }
        if(message==WM_LBUTTONUP || message==WM_CAPTURECHANGED) {
            dialog->drawing=false;
            if(GetCapture()==window) ReleaseCapture();
        }
    }
    if(dialog && (message==WM_CLOSE || (message==WM_COMMAND && (LOWORD(w)==IDOK || LOWORD(w)==IDCANCEL || LOWORD(w)==107)))) {
        dialog->saved=message==WM_COMMAND && LOWORD(w)==IDOK;
        dialog->append=message==WM_COMMAND && LOWORD(w)==107;
        dialog->finished=true;
        return 0;
    }
    return DefWindowProcW(window,message,w,l);
}

std::optional<std::string> askForNote(HWND owner,const std::filesystem::path& screenshot,bool& append) {
    const auto instance=GetModuleHandleW(nullptr);
    WNDCLASSW type{};
    type.lpfnWndProc=noteProc;
    type.hInstance=instance;
    type.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    type.hbrBackground=GetSysColorBrush(COLOR_WINDOW);
    type.lpszClassName=L"DarkCraftBugNote";
    if(!RegisterClassW(&type) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) return std::nullopt;
    NoteDialog dialog;
    Gdiplus::Bitmap image(screenshot.c_str());
    if(image.GetLastStatus()==Gdiplus::Ok && image.GetWidth() && image.GetHeight()) {
        dialog.image=&image;
        const auto scale=std::min(720.f/image.GetWidth(),340.f/image.GetHeight());
        dialog.preview.Width=image.GetWidth()*scale;
        dialog.preview.Height=image.GetHeight()*scale;
        dialog.preview.X=380.f-dialog.preview.Width/2;
        dialog.preview.Y=44.f+(340.f-dialog.preview.Height)/2;
    }
    RECT outer{}, bounds{0,0,760,585};
    GetWindowRect(owner,&outer);
    constexpr DWORD style=WS_POPUP|WS_CAPTION|WS_SYSMENU;
    AdjustWindowRect(&bounds,style,FALSE);
    const auto window=CreateWindowExW(WS_EX_DLGMODALFRAME|WS_EX_CONTROLPARENT,
        type.lpszClassName,L"Report an issue",style,(outer.left+outer.right-760)/2,
        std::max(0L,(outer.top+outer.bottom-585)/2),bounds.right-bounds.left,bounds.bottom-bounds.top,
        owner,nullptr,instance,&dialog);
    if(!window) return std::nullopt;
    const auto control=[&](const wchar_t* name,const wchar_t* text,DWORD flags,int x,int y,int width,
                           int height,int id=0,DWORD ex=0) {
        const auto child=CreateWindowExW(ex,name,text,WS_CHILD|WS_VISIBLE|flags,x,y,width,height,window,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),instance,nullptr);
        SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),FALSE);
        return child;
    };
    control(L"STATIC",L"Mark the screenshot, then describe what happened.",0,20,14,710,24);
    control(L"BUTTON",L"Draw",WS_TABSTOP,20,396,75,30,104);
    control(L"BUTTON",L"Text",WS_TABSTOP,102,396,75,30,105);
    dialog.label=control(L"EDIT",L"",WS_TABSTOP|ES_AUTOHSCROLL,185,396,440,30,102,WS_EX_CLIENTEDGE);
    SendMessageW(dialog.label,EM_SETLIMITTEXT,100,0);
    control(L"BUTTON",L"Clear marks",WS_TABSTOP,634,396,106,30,106);
    dialog.edit=control(L"EDIT",L"",WS_TABSTOP|WS_VSCROLL|ES_MULTILINE|ES_WANTRETURN|ES_AUTOVSCROLL,
                        20,438,720,91,101,WS_EX_CLIENTEDGE);
    SendMessageW(dialog.edit,EM_SETLIMITTEXT,3500,0);
    control(L"BUTTON",L"Append to previous",WS_TABSTOP,20,539,150,34,107);
    control(L"BUTTON",L"Save report",WS_TABSTOP|BS_DEFPUSHBUTTON,508,539,110,34,IDOK);
    control(L"BUTTON",L"Skip note",WS_TABSTOP,630,539,110,34,IDCANCEL);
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
    append=dialog.append;
    std::optional<std::string> note;
    if(dialog.saved) {
        std::wstring value(std::size_t(GetWindowTextLengthW(dialog.edit))+1,L'\0');
        value.resize(GetWindowTextW(dialog.edit,value.data(),int(value.size())));
        const auto encoded=std::filesystem::path(value).u8string();
        note=std::string(encoded.begin(),encoded.end());
    }
    if(dialog.image && (!dialog.labels.empty() || !dialog.strokes.empty())) {
        Gdiplus::Bitmap annotated(image.GetWidth(),image.GetHeight(),PixelFormat32bppARGB);
        Gdiplus::RectF box(0,0,float(image.GetWidth()),float(image.GetHeight()));
        {
            Gdiplus::Graphics canvas(&annotated);
            canvas.DrawImage(&image,box);
            paintAnnotations(canvas,dialog,box);
        }
        const CLSID png{0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
        annotated.Save((screenshot.parent_path()/L"annotated.png").c_str(),&png);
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
std::filesystem::path previousNote(const std::filesystem::path& root) {
    namespace fs=std::filesystem;
    fs::path newest;
    for(const auto& entry:fs::directory_iterator(root)) {
        if(!entry.is_directory() || entry.path().filename()<=newest.filename()) continue;
        const auto id=entry.path().filename().string();
        if(id.empty() || id.find_first_not_of("0123456789-")!=std::string::npos) continue;
        std::ifstream report(entry.path()/"report.json");
        const std::string record((std::istreambuf_iterator<char>(report)),{});
        const auto key=record.find("\"description\"");
        if(key==std::string::npos) continue;
        const auto colon=record.find(':',key+13);
        if(colon==std::string::npos) continue;
        const auto start=record.find_first_not_of(" \t\r\n",colon+1);
        if(start==std::string::npos || record[start]!='"') continue;
        const auto content=record.find_first_not_of(" \t\r\n",start+1);
        if(content==std::string::npos || record[content]=='"') continue;
        newest=entry.path();
    }
    return newest;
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
        bool append=false;
        const auto note=owner ? askForNote(owner,directory/"screenshot.png",append) : std::optional<std::string>{"Automated F1 capture"};
        const bool marked=fs::exists(directory/"annotated.png");
        const auto parent=append?previousNote(root):fs::path{};
        if(append && (parent.empty() || !captured)) {
            fs::remove(directory/"annotated.png");
            fs::remove(directory/"screenshot.png");
            fs::remove(directory);
            const auto message=parent.empty()?L"No earlier F1 report has a note.":L"The screenshot could not be captured.";
            MessageBoxW(owner,message,L"Could not append screenshot",MB_OK|MB_ICONINFORMATION);
            return "Screenshot attachment canceled";
        }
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
               << ",\n  \"screenshot\": " << (marked ? "\"annotated.png\"" : captured ? "\"screenshot.png\"" : "null")
               << ",\n  \"original_screenshot\": " << (captured ? "\"screenshot.png\"" : "null")
               << ",\n  \"annotation\": " << (marked?"\"annotated.png\"":"null")
               << ",\n  \"description\": \"" << escapeJson(note.value_or("")) << "\""
               << (append ? ",\n  \"appended_to\": \""+parent.filename().string()+"\"" : "")
               << ",\n  \"reproduction\": [],\n  \"investigation\": null,\n  \"fix\": null,\n  \"verification\": null\n}\n";
        report.close();
        if (!report) return "Could not write bug report";
        fs::rename(directory / "report.tmp", directory / "report.json");
        if(append) {
            const auto attachments=parent/"attachments";
            fs::create_directories(attachments);
            fs::rename(directory,attachments/id);
            return "Screenshot attached to "+parent.filename().string();
        }
        return captured ? "Bug " + id + " captured" : "Bug " + id + " saved | PNG failed";
    } catch (const fs::filesystem_error&) {
        return "Could not save bug report";
    }
}
}
