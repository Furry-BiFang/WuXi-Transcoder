#include <windows.h>

constexpr int limit=65535;
static wchar_t input[limit+2], result[limit*3+2], level1[3755];
static unsigned char bytes[limit*3+8];
static HWND edit[2], label[2], status;
static HINSTANCE instance;

static void loadTable(){
    for(int i=0;i<3755;i++){
        char pair[]={char(0xb0+i/94),char(0xa1+i%94)};
        MultiByteToWideChar(936,0,pair,2,level1+i,1);
    }
}

static wchar_t recover(unsigned char* p,int known){
    wchar_t hit=0;
    for(int i=0;i<3755;i++){
        wchar_t c=level1[i];
        if(known>0 && ((c>>12)!=(p[0]&15) || (known==2 && ((c>>6)&63)!=(p[1]&63)))) continue;
        if(known<0 && (c&4095)!=(((p[1]&63)<<6)|(p[2]&63))) continue;
        if(hit) return 0xfffd;
        hit=c;
    }
    return hit?hit:0xfffd;
}

static int decode(int n,wchar_t* out,bool marked){
    int k=0,good=0,missing=0;
    for(int i=0;i<n;){
        auto p=bytes+i;
        if(*p==0xff){
            int skip=(n-i>=3 && (p[1]&192)==128 && (p[2]&192)==128)?3:1;
            out[k++]=skip==3?recover(p,-1):0xfffd;
            ++missing;
            i+=skip;
            continue;
        }
        if(*p<0xc2 || *p>0xf4) return 0;
        int length=*p<0xe0?2:*p<0xf0?3:4;
        int j=1;
        while(j<length && i+j<n && (p[j]&192)==128) ++j;
        if(j<length && length==3 && i+j<n && p[j]==0xff){
            out[k++]=recover(p,j);
            ++missing;
            i+=j+1;
        }else{
            if(j!=length) return 0;
            int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,(char*)p,j,out+k,2);
            if(!count) return 0;
            if(out[k]>=0x3000) ++good;
            k+=count;
            i+=j;
        }
    }
    return marked || good || (missing && k>1 && n>k)?k:0;
}

static int headerEnd(int i,int size){
    if(i && input[i-1]!=10 && input[i-1]!=13) return i;
    int j=i;
    while(j<size && input[j]!=10 && input[j]!=13) ++j;
    if(j==size || j-i<8) return i;
    for(int t=0;t<8;++t){
        wchar_t c=input[j-8+t];
        if(t==2 || t==5 ? c!=':' : (c<'0' || c>'9')) return i;
    }
    return j;
}

static bool copyHeader(int& i,int size,int& o){
    int end=headerEnd(i,size);
    if(end==i) return false;
    while(i<end) result[o++]=input[i++];
    return true;
}

static int restore(int size){
    int o=0,hits=0;
    for(int i=0;i<size;){
        if(copyHeader(i,size,o)) continue;
        int start=i,n=0;
        bool marked=false;
        while(i<size && input[i]>=128){
            wchar_t c=input[i];
            if(c==0xfffd){ bytes[n++]=0xff; }
            else if(c>=0x2800 && c<=0x283f){bytes[n++]=(unsigned char)(c-0x2800+192); marked=true;}
            else if(c>=0xff61 && c<=0xff9f){
                bytes[n++]=(unsigned char)(c-0xff61+0x81);
                marked=true;
            }else{
                BOOL lost=FALSE;
                int m=WideCharToMultiByte(936,WC_NO_BEST_FIT_CHARS,input+i,1,(char*)bytes+n,2,nullptr,&lost);
                if(lost || !m) break;
                n+=m;
            }
            ++i;
        }
        int count=decode(n,result+o,marked);
        if(count){
            o+=count;
            ++hits;
        }else{
            if(i==start) ++i;
            while(start<i) result[o++]=input[start++];
        }
    }
    result[o]=0;
    return hits;
}

static void encode(int size){
    int o=0;
    for(int i=0;i<size;){
        if(copyHeader(i,size,o)) continue;
        if(input[i]<128){result[o++]=input[i++]; continue;}
        int start=i;
        while(i<size && input[i]>=128) ++i;
        int n=WideCharToMultiByte(CP_UTF8,0,input+start,i-start,(char*)bytes,sizeof(bytes),nullptr,nullptr);
        for(int j=0;j<n;){
            if(bytes[j]==128){result[o++]=0x20ac; ++j; continue;}
            wchar_t c=0;
            if(j+1<n && bytes[j+1]!=128 &&
                MultiByteToWideChar(936,MB_ERR_INVALID_CHARS,(char*)bytes+j,2,&c,1)){
                result[o++]=c;
                j+=2;
            }else{
                result[o++]=bytes[j]>=192?wchar_t(0x2800+bytes[j]-192):wchar_t(0xff61+bytes[j]-129);
                ++j;
            }
        }
    }
    result[o]=0;
}

static void convert(){
    if(!status) return;
    int size=GetWindowTextW(edit[0],input,limit+1);
    if(!restore(size)) encode(size);
    SetWindowTextW(edit[1],result);
}

static WNDPROC original;
static LRESULT CALLBACK inputProc(HWND h,UINT m,WPARAM w,LPARAM l){
    LRESULT value=CallWindowProc(original,h,m,w,l);
    if(m==WM_SETTEXT) convert();
    return value;
}

static HFONT font;
static HWND child(HWND parent,LPCWSTR cls,LPCWSTR text,DWORD flags,int id){
    HWND c=CreateWindowW(cls,text,WS_CHILD|WS_VISIBLE|flags,0,0,1,1,parent,(HMENU)id,instance,nullptr);
    SendMessage(c,WM_SETFONT,(WPARAM)font,0);
    return c;
}

static LRESULT CALLBACK window(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_CREATE:{
        font=CreateFontW(-12,0,0,0,400,0,0,0,GB2312_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
        for(int i=0;i<2;i++){
            label[i]=child(hwnd,L"STATIC",i?L"结果：":L"打字：",0,10+i);
            edit[i]=child(hwnd,L"EDIT",L"",WS_TABSTOP|WS_BORDER|ES_MULTILINE|ES_AUTOVSCROLL|ES_WANTRETURN|(i?ES_READONLY:0),100+i);
            SendMessage(edit[i],EM_SETLIMITTEXT,i?limit*3:limit,0);
            if(!i) original=(WNDPROC)SetWindowLongPtr(edit[i],GWLP_WNDPROC,(LONG_PTR)inputProc);
        }
        status=child(hwnd,L"STATIC",L" 码表：3755 字",SS_SUNKEN|SS_CENTERIMAGE,103);
        return 0;
    }
    case WM_GETMINMAXINFO:
        ((MINMAXINFO*)lp)->ptMinTrackSize={232,300};
        return 0;
    case WM_SIZE:{
        if(wp==SIZE_MINIMIZED) return 0;
        int w=LOWORD(lp),h=HIWORD(lp),height=(h-100)/2;
        for(int i=0;i<2;i++){
            int top=i?height+54:25;
            MoveWindow(label[i],8,top-19,68,17,TRUE);
            MoveWindow(edit[i],6,top,w-16,height,TRUE);
            RECT box={3,2,w-20,height-3};
            SendMessage(edit[i],EM_SETRECT,0,(LPARAM)&box);
        }
        MoveWindow(status,6,h-38,w-16,20,TRUE);
        return 0;
    }
    case WM_CTLCOLORSTATIC:
        SetBkColor((HDC)wp,RGB(255,255,255));
        SetTextColor((HDC)wp,RGB(15,15,15));
        return (LRESULT)GetStockObject(WHITE_BRUSH);
    case WM_COMMAND:
        if(LOWORD(wp)==100 && HIWORD(wp)==EN_CHANGE) convert();
        return 0;
    case WM_SETFOCUS: SetFocus(edit[0]); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProc(hwnd,msg,wp,lp);
}

extern "C" void start(){
    SetProcessDPIAware();
    instance=GetModuleHandle(nullptr);
    loadTable();
    WNDCLASS wc={};
    wc.hbrBackground=(HBRUSH)GetStockObject(WHITE_BRUSH);
    wc.lpfnWndProc=window;
    wc.hInstance=instance;
    wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
    wc.lpszClassName=L"TextDecoder3755";
    RegisterClass(&wc);
    RECT area;
    SystemParametersInfo(SPI_GETWORKAREA,0,&area,0);
    HWND wnd=CreateWindow(wc.lpszClassName,L"转码器",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,
        (area.left+area.right-260)/2,(area.top+area.bottom-479)/2,260,479,nullptr,nullptr,instance,nullptr);
    if(!wnd) ExitProcess(2);
    ShowWindow(wnd,SW_SHOW);
    MSG m;
    while(GetMessage(&m,nullptr,0,0)>0){
        if(m.message==WM_KEYDOWN && m.wParam=='A' && GetKeyState(VK_CONTROL)<0)
            SendMessage(m.hwnd,EM_SETSEL,0,-1);
        else if(m.message==WM_KEYDOWN && m.wParam==VK_TAB)
            SetFocus(GetNextDlgTabItem(wnd,GetFocus(),GetKeyState(VK_SHIFT)<0));
        else{
            TranslateMessage(&m);
            DispatchMessage(&m);
        }
    }
    ExitProcess(0);
}
