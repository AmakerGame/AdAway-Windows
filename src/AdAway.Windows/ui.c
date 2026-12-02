#include "app.h"
#include <commctrl.h>
#include <shellapi.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <windowsx.h>

#define WM_APP_DONE (WM_APP + 1)
static const COLORREF BG=RGB(17,17,17), CARD=RGB(66,66,66), BAR=RGB(43,43,43), RED=RGB(183,28,28), FG=RGB(245,245,245), MUTED=RGB(204,204,204), PALE=RGB(218,218,218);
UINT g_uiDpi=96;
int UI_Scale(int logicalPixels){return MulDiv(logicalPixels,(int)g_uiDpi,96);}
static int UI_Unscale(int physicalPixels){return MulDiv(physicalPixels,96,(int)g_uiDpi);}
static UINT QueryWindowDpi(HWND hwnd)
{
 typedef UINT (WINAPI *GetDpiForWindowFn)(HWND);
 HMODULE user32=GetModuleHandleW(L"user32.dll");
 GetDpiForWindowFn getDpi=(GetDpiForWindowFn)GetProcAddress(user32,"GetDpiForWindow");
 if(getDpi)return getDpi(hwnd);
 HDC dc=GetDC(hwnd);if(!dc)return 96;
 int dpi=GetDeviceCaps(dc,LOGPIXELSX);ReleaseDC(hwnd,dc);
 return dpi>0?(UINT)dpi:96;
}
static BOOL CALLBACK SetChildFont(HWND child, LPARAM font)
{
 SendMessageW(child,WM_SETFONT,(WPARAM)font,TRUE);
 return TRUE;
}
static void UpdateAppFont(void)
{
 HFONT previous=g_app.font;
 HFONT replacement=CreateFontW(-UI_Scale(15),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
  OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
 if(!replacement)return;
 g_app.font=replacement;
 if(g_app.window)EnumChildWindows(g_app.window,SetChildFont,(LPARAM)replacement);
 if(previous&&GetObjectType(previous)==OBJ_FONT)DeleteObject(previous);
}
void UI_InitDpi(void)
{
 HDC dc=GetDC(NULL);if(!dc)return;
 int dpi=GetDeviceCaps(dc,LOGPIXELSX);ReleaseDC(NULL,dc);
 if(dpi>0)g_uiDpi=(UINT)dpi;
 UpdateAppFont();
}
static HWND Add(HWND parent, const wchar_t *klass, const wchar_t *text, DWORD style, int id)
{
 if(wcscmp(klass,L"BUTTON")==0)style|=BS_OWNERDRAW|WS_TABSTOP;
 HWND control=CreateWindowExW(0,klass,text,WS_CHILD|WS_VISIBLE|style,0,0,UI_Scale(10),UI_Scale(10),
  parent,(HMENU)(INT_PTR)id,GetModuleHandleW(NULL),NULL);
 if(control&&g_app.font)SendMessageW(control,WM_SETFONT,(WPARAM)g_app.font,TRUE);
 return control;
}
static void Place(HWND h,int x,int y,int w,int height){if(h)MoveWindow(h,UI_Scale(x),UI_Scale(y),UI_Scale(w),UI_Scale(height),TRUE);}
static void SaveEdits(void);
static void Text(HDC dc,int x,int y,const wchar_t *s,int size,COLORREF color,BOOL bold)
{ size=UI_Scale(size);HFONT f=CreateFontW(-size,0,0,0,bold?FW_BOLD:FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI"); HFONT old=SelectObject(dc,f); SetBkMode(dc,TRANSPARENT); SetTextColor(dc,color); TextOutW(dc,UI_Scale(x),UI_Scale(y),s,(int)wcslen(s)); SelectObject(dc,old); DeleteObject(f); }
static void CardColor(HDC dc,int x,int y,int w,int h,COLORREF color)
{
 x=UI_Scale(x);y=UI_Scale(y);w=UI_Scale(w);h=UI_Scale(h);
 HBRUSH brush=CreateSolidBrush(color);HPEN pen=CreatePen(PS_NULL,0,color);
 HGDIOBJ oldBrush=SelectObject(dc,brush),oldPen=SelectObject(dc,pen);
 RoundRect(dc,x,y,x+w,y+h,UI_Scale(16),UI_Scale(16));
 SelectObject(dc,oldBrush);SelectObject(dc,oldPen);DeleteObject(brush);DeleteObject(pen);
}
static void Card(HDC dc,int x,int y,int w,int h){CardColor(dc,x,y,w,h,CARD);}
static void CenterText(HDC dc,int x,int y,int w,const wchar_t*s,int size,COLORREF color,BOOL bold){x=UI_Scale(x);y=UI_Scale(y);w=UI_Scale(w);size=UI_Scale(size);SIZE z;HFONT f=CreateFontW(-size,0,0,0,bold?FW_BOLD:FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");HFONT old=SelectObject(dc,f);GetTextExtentPoint32W(dc,s,(int)wcslen(s),&z);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,color);TextOutW(dc,x+(w-z.cx)/2,y,s,(int)wcslen(s));SelectObject(dc,old);DeleteObject(f);}
static void ClearControls(HWND hwnd){HWND c=GetWindow(hwnd,GW_CHILD);while(c){HWND next=GetWindow(c,GW_HWNDNEXT);DestroyWindow(c);c=next;}g_app.sourceList=g_app.sourceNameEdit=g_app.sourceUrlEdit=g_app.allowEdit=g_app.blockEdit=NULL;}
static void CreatePageControls(HWND hwnd)
{
 if(g_app.page==PAGE_SETUP){
  Add(hwnd,L"BUTTON",L"Use Windows hosts file",BS_PUSHBUTTON|BS_OWNERDRAW|WS_TABSTOP,ID_CHOOSE_METHOD);
  Add(hwnd,L"BUTTON",L"VPN mode unavailable",BS_PUSHBUTTON|BS_OWNERDRAW|WS_TABSTOP,ID_VPN_METHOD);
 }else if(g_app.page==PAGE_SOURCES){
  Add(hwnd,L"BUTTON",L"‹  Overview",BS_PUSHBUTTON,ID_HOME);
  g_app.sourceList=Add(hwnd,L"LISTBOX",L"",LBS_NOTIFY|WS_VSCROLL|WS_BORDER,1);
  for(int i=0;i<g_app.settings.sourceCount;i++){
   wchar_t row[300];
   _snwprintf_s(row,300,_TRUNCATE,L"%s%s  —  %s",g_app.settings.sources[i].enabled?L"✓  ":L"○  ",g_app.settings.sources[i].name,g_app.settings.sources[i].url);
   SendMessageW(g_app.sourceList,LB_ADDSTRING,0,(LPARAM)row);
  }
  if(g_app.selectedSource>=0&&g_app.selectedSource<g_app.settings.sourceCount){
   HostSource *source=&g_app.settings.sources[g_app.selectedSource];
   SendMessageW(g_app.sourceList,LB_SETCURSEL,g_app.selectedSource,0);
   g_app.sourceNameEdit=Add(hwnd,L"EDIT",source->name,ES_AUTOHSCROLL|WS_BORDER,2);
   g_app.sourceUrlEdit=Add(hwnd,L"EDIT",source->url,ES_AUTOHSCROLL|WS_BORDER,3);
  }else{
   g_app.sourceNameEdit=Add(hwnd,L"EDIT",L"",ES_AUTOHSCROLL|WS_BORDER,2);
   g_app.sourceUrlEdit=Add(hwnd,L"EDIT",L"",ES_AUTOHSCROLL|WS_BORDER,3);
  }
  Add(hwnd,L"BUTTON",L"Add source",BS_PUSHBUTTON,ID_ADD);
  Add(hwnd,L"BUTTON",L"Save source",BS_PUSHBUTTON,ID_SAVE);
  Add(hwnd,L"BUTTON",L"Enable / disable",BS_PUSHBUTTON,ID_TOGGLE_SOURCE);
 }else if(g_app.page==PAGE_RULES){
  Add(hwnd,L"BUTTON",L"‹  Overview",BS_PUSHBUTTON,ID_HOME);
  g_app.allowEdit=Add(hwnd,L"EDIT",g_app.settings.allowedText,ES_MULTILINE|ES_AUTOVSCROLL|WS_VSCROLL|WS_BORDER,4);
  g_app.blockEdit=Add(hwnd,L"EDIT",g_app.settings.blockedText,ES_MULTILINE|ES_AUTOVSCROLL|WS_VSCROLL|WS_BORDER,5);
  Add(hwnd,L"BUTTON",L"Save lists",BS_PUSHBUTTON,ID_SAVE);
 }else if(g_app.page==PAGE_PREFERENCES){
  Add(hwnd,L"BUTTON",L"‹  AdAway",BS_PUSHBUTTON,ID_HOME);
  Add(hwnd,L"BUTTON",L"Change protection method",BS_PUSHBUTTON,ID_CHOOSE_METHOD);
  Add(hwnd,L"BUTTON",L"Restore original hosts file",BS_PUSHBUTTON,ID_RESTORE);
 }
}
static void Layout(HWND hwnd)
{
 RECT r;GetClientRect(hwnd,&r);
 int w=UI_Unscale(r.right),h=UI_Unscale(r.bottom),p=24;
 if(g_app.page==PAGE_HOME||g_app.page==PAGE_SETUP){
  if(g_app.page==PAGE_HOME){if(GetWindow(hwnd,GW_CHILD))ClearControls(hwnd);return;}
  BOOL setupReady=IsWindow(GetDlgItem(hwnd,ID_CHOOSE_METHOD))&&IsWindow(GetDlgItem(hwnd,ID_VPN_METHOD));
  if(!setupReady){ClearControls(hwnd);CreatePageControls(hwnd);}
  int margin=32,gap=24,cardW=(w-2*margin-gap)/2;
  if(cardW<220){margin=20;gap=16;cardW=(w-2*margin-gap)/2;}
  int headerY=(int)(h*.25);if(headerY<150)headerY=150;if(headerY>200)headerY=200;
  int cardY=headerY+50,cardH=300;
  Place(GetDlgItem(hwnd,ID_CHOOSE_METHOD),margin+18,cardY+cardH-56,cardW-36,40);
  Place(GetDlgItem(hwnd,ID_VPN_METHOD),margin+cardW+gap+18,cardY+cardH-56,cardW-36,40);
  return;
 }
 BOOL controlsReady=g_app.page==PAGE_SOURCES?IsWindow(g_app.sourceList):
  g_app.page==PAGE_RULES?IsWindow(g_app.allowEdit):IsWindow(GetDlgItem(hwnd,ID_RESTORE));
 if(!controlsReady){ClearControls(hwnd);CreatePageControls(hwnd);}
 int contentW=w-2*p;if(contentW<320)contentW=320;
 Place(GetDlgItem(hwnd,ID_HOME),p,12,130,36);
 if(g_app.page==PAGE_SOURCES){
  int listH=h-390;if(listH<180)listH=180;if(listH>360)listH=360;
  int detailsY=132+listH+16;
  Place(g_app.sourceList,p,132,contentW,listH);
  Place(g_app.sourceNameEdit,p,detailsY+28,contentW,32);
  Place(g_app.sourceUrlEdit,p,detailsY+68,contentW,32);
  int groupW=450;if(groupW>contentW)groupW=contentW;
  int buttonX=p+(contentW-groupW)/2;
  Place(GetDlgItem(hwnd,ID_ADD),buttonX,h-52,142,38);
  Place(GetDlgItem(hwnd,ID_SAVE),buttonX+150,h-52,142,38);
  Place(GetDlgItem(hwnd,ID_TOGGLE_SOURCE),buttonX+300,h-52,150,38);
 }else if(g_app.page==PAGE_RULES){
  int editH=(h-230)/2;if(editH<120)editH=120;
  int secondLabel=112+editH+18;
  Place(g_app.allowEdit,p,88,contentW,editH);
  Place(g_app.blockEdit,p,secondLabel+24,contentW,editH);
  Place(GetDlgItem(hwnd,ID_SAVE),p,h-48,contentW,38);
 }else{
  Place(GetDlgItem(hwnd,ID_CHOOSE_METHOD),p,286,contentW,42);
  Place(GetDlgItem(hwnd,ID_RESTORE),p,342,contentW,42);
 }
}
void UI_Refresh(HWND hwnd){InvalidateRect(hwnd,NULL,TRUE);}
void UI_SetPage(HWND hwnd,AppPage page){SaveEdits();ClearControls(hwnd);g_app.drawerOpen=FALSE;g_app.page=page;Layout(hwnd);InvalidateRect(hwnd,NULL,TRUE);}
void UI_UpdateControls(HWND hwnd){(void)hwnd;}
typedef struct WorkerData {ApplyResult result;Settings settings;RuleSet blocked,allowed,redirected;HWND owner;BOOL restore;} WorkerData;
static BOOL IsProcessElevated(void)
{
 HANDLE token=NULL;TOKEN_ELEVATION elevation={0};DWORD size=0;
 if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token))return FALSE;
 BOOL ok=GetTokenInformation(token,TokenElevation,&elevation,sizeof(elevation),&size);
 CloseHandle(token);
 return ok&&elevation.TokenIsElevated;
}
static BOOL RelaunchElevated(HWND hwnd,const wchar_t *arguments)
{
 wchar_t executable[MAX_PATH];DWORD length=GetModuleFileNameW(NULL,executable,MAX_PATH);
 if(!length||length>=MAX_PATH)return FALSE;
 wchar_t parameters[MAX_PATH+64];
 if(_snwprintf_s(parameters,_countof(parameters),_TRUNCATE,L"%s --settings-dir \"%s\"",arguments,g_app.settings.appData)<0)return FALSE;
 SHELLEXECUTEINFOW launch={0};launch.cbSize=sizeof(launch);launch.fMask=SEE_MASK_NOCLOSEPROCESS;
 launch.lpVerb=L"runas";launch.lpFile=executable;launch.lpParameters=parameters;launch.nShow=SW_SHOWNORMAL;
 if(!ShellExecuteExW(&launch))return FALSE;
 if(launch.hProcess)CloseHandle(launch.hProcess);
 PostMessageW(hwnd,WM_CLOSE,0,0);
 return TRUE;
}
static void FreeWorkerData(WorkerData *d)
{
 RuleSet_Free(&d->blocked);RuleSet_Free(&d->allowed);RuleSet_Free(&d->redirected);free(d);
}
static DWORD WINAPI ApplyWorker(void *arg)
{
 WorkerData *d=(WorkerData*)arg;
 if(d->restore){
  d->result.success=Hosts_Restore(&d->settings);
  if(!d->result.success)wcscpy_s(d->result.message,512,L"Could not restore the saved hosts file. Check administrator access and file permissions.");
 }else{
  RuleSet_Init(&d->blocked);RuleSet_Init(&d->allowed);RuleSet_Init(&d->redirected);
  if(Blocklist_Build(&d->settings,&d->blocked,&d->allowed,&d->redirected,&d->result)){
   if(!Hosts_Apply(&d->settings,&d->blocked,&d->allowed,&d->redirected)){
    d->result.success=FALSE;
    wcscpy_s(d->result.message,512,L"Could not safely update the Windows hosts file. Check administrator access and file permissions.");
   }else d->result.success=TRUE;
  }
 }
 if(!PostMessageW(d->owner,WM_APP_DONE,0,(LPARAM)d))FreeWorkerData(d);
 return 0;
}
static void StartHostsOperation(HWND hwnd,BOOL restore)
{
 if(g_app.busy)return;
 if(!IsProcessElevated()){
  SaveEdits();
  if(RelaunchElevated(hwnd,restore?L"--restore":L"--apply"))return;
  DWORD error=GetLastError();
  if(error==ERROR_CANCELLED)wcscpy_s(g_app.status,256,L"Administrator approval was cancelled. Protection was not changed.");
  else wcscpy_s(g_app.status,256,L"Could not request administrator access. Protection was not changed.");
  InvalidateRect(hwnd,NULL,TRUE);
  if(g_app.page!=PAGE_HOME)MessageBoxW(hwnd,g_app.status,APP_TITLE,MB_ICONINFORMATION);
  return;
 }
 WorkerData*d=(WorkerData*)calloc(1,sizeof(*d));
 if(!d){wcscpy_s(g_app.status,256,L"Not enough memory to start the update.");InvalidateRect(hwnd,NULL,TRUE);MessageBoxW(hwnd,g_app.status,APP_TITLE,MB_ICONERROR);return;}
 memcpy(&d->settings,&g_app.settings,sizeof(d->settings));d->owner=hwnd;d->restore=restore;
 g_app.busy=TRUE;wcscpy_s(g_app.status,256,restore?L"Restoring original hosts file…":L"Updating host sources…");InvalidateRect(hwnd,NULL,TRUE);
 HANDLE thread=CreateThread(NULL,0,ApplyWorker,d,0,NULL);
 if(thread)CloseHandle(thread);
 else{FreeWorkerData(d);g_app.busy=FALSE;wcscpy_s(g_app.status,256,L"Windows could not start the update worker.");InvalidateRect(hwnd,NULL,TRUE);MessageBoxW(hwnd,g_app.status,APP_TITLE,MB_ICONERROR);}
}
void UI_StartApply(HWND hwnd)
{
 if(g_app.settings.method==METHOD_VPN){
  MessageBoxW(hwnd,L"VPN filtering is not included in this Windows portable build. Choose the Windows hosts-file method in Preferences.",APP_TITLE,MB_ICONINFORMATION);
  return;
 }
 if(g_app.settings.method!=METHOD_HOSTS){UI_SetPage(hwnd,PAGE_SETUP);return;}
 StartHostsOperation(hwnd,FALSE);
}
void UI_StartRestore(HWND hwnd){StartHostsOperation(hwnd,TRUE);}
typedef struct HomeGeometry {int area,barY,header,statY,statH,sourceY,sourceH,tileY,tileCardY,tileH,margin,tileW,gap;} HomeGeometry;
static HomeGeometry HomeGeo(int w,int h)
{
 HomeGeometry g={0};
 g.area=h;g.barY=h-64;g.header=(int)(h*.25);
 g.statH=96;g.statY=g.header-g.statH/2;
 g.sourceH=132;g.sourceY=g.statY+g.statH+24;
 g.tileH=80;g.tileY=g.sourceY+g.sourceH+34;g.tileCardY=g.tileY;
 g.margin=16;
 int inner=w-2*g.margin;
 if(inner<300)inner=300;
 /* This follows the 1 : 0.2 : 1 : 0.2 : 1 weights in home_content.xml. */
 g.gap=(int)(inner*(.2/3.4));
 g.tileW=(inner-2*g.gap)/3;
 return g;
}
static void DrawIconCentered(HDC dc,HICON icon,int cx,int cy,int size)
{
 if(icon)DrawIconEx(dc,UI_Scale(cx-size/2),UI_Scale(cy-size/2),icon,UI_Scale(size),UI_Scale(size),0,NULL,DI_NORMAL);
}
static void DrawIconAt(HDC dc,int x,int y,HICON icon,int size)
{
 if(icon)DrawIconEx(dc,UI_Scale(x),UI_Scale(y),icon,UI_Scale(size),UI_Scale(size),0,NULL,DI_NORMAL);
}
static void FillCircle(HDC dc,int cx,int cy,int radius,COLORREF color)
{
 cx=UI_Scale(cx);cy=UI_Scale(cy);radius=UI_Scale(radius);
 HBRUSH brush=CreateSolidBrush(color);HPEN pen=CreatePen(PS_NULL,0,color);
 HGDIOBJ oldBrush=SelectObject(dc,brush),oldPen=SelectObject(dc,pen);
 Ellipse(dc,cx-radius,cy-radius,cx+radius+1,cy+radius+1);
 SelectObject(dc,oldBrush);SelectObject(dc,oldPen);DeleteObject(brush);DeleteObject(pen);
}
static void DrawHome(HDC dc,int w,int h)
{
 int logicalW=UI_Unscale(w),logicalH=UI_Unscale(h);
 HomeGeometry g=HomeGeo(logicalW,logicalH);
 RECT all={0,0,w,h},header={0,0,w,UI_Scale(g.header)};
 HBRUSH background=CreateSolidBrush(BG),primary=CreateSolidBrush(RED);
 FillRect(dc,&all,background);FillRect(dc,&header,primary);
 DeleteObject(background);DeleteObject(primary);

 Text(dc,logicalW-58,18,L"6.1.4",14,PALE,FALSE);
 int brandY=(int)(g.header*.30),maxBrandY=g.statY-92;
 if(brandY>maxBrandY)brandY=maxBrandY;
 if(brandY<0)brandY=0;
 if(g_app.logo)DrawIconAt(dc,g.margin+18,brandY,g_app.logo,76);
 Text(dc,g.margin+116,brandY+3,L"AdAway",27,FG,FALSE);
 Text(dc,g.margin+116,brandY+38,L"Open Source ad blocker",20,PALE,FALSE);

 const wchar_t *labels[]={L"Blocked",L"Allowed",L"Redirected"};
 const size_t values[]={g_app.blockedCount,g_app.allowedCount,g_app.redirectedCount};
 const HomeIcon badgeIcons[]={HOME_ICON_BLOCKED,HOME_ICON_ALLOWED,HOME_ICON_REDIRECTED};
 for(int i=0;i<3;i++){
  int x=g.margin+i*(g.tileW+g.gap),cx=x+g.tileW/2;
  Card(dc,x,g.statY,g.tileW,g.statH);
  FillCircle(dc,cx,g.statY,21,CARD);
  DrawIconCentered(dc,g_app.homeIcons[badgeIcons[i]],cx,g.statY,32);
  wchar_t value[32];_snwprintf_s(value,32,_TRUNCATE,L"%zu",values[i]);
  CenterText(dc,x,g.statY+30,g.tileW,value,29,FG,TRUE);
  CenterText(dc,x,g.statY+67,g.tileW,labels[i],19,MUTED,FALSE);
 }

 int sx=g.margin,sw=logicalW-2*g.margin,sy=g.sourceY,sh=g.sourceH;
 Card(dc,sx,sy,sw,sh);
 DrawIconAt(dc,sx+48,sy+40,g_app.homeIcons[HOME_ICON_BOOKMARK],48);
 int textX=sx+119,textW=sw-190,enabled=0,stale;
 wchar_t current[100],outdated[100];
 for(int i=0;i<g_app.settings.sourceCount;i++)if(g_app.settings.sources[i].enabled)enabled++;
 _snwprintf_s(current,100,_TRUNCATE,L"%d up-to-date source%s",g_app.updatedSources,g_app.updatedSources==1?L"":L"s");
 stale=enabled-g_app.updatedSources;if(stale<0)stale=0;
 _snwprintf_s(outdated,100,_TRUNCATE,L"%d outdated source%s",stale,stale==1?L"":L"s");
 CenterText(dc,textX,sy+31,textW,current,18,MUTED,FALSE);
 CenterText(dc,textX,sy+81,textW,outdated,18,MUTED,FALSE);
 DrawIconAt(dc,sx+sw-48,sy+16,g_app.homeIcons[HOME_ICON_SYNC],32);
 DrawIconAt(dc,sx+sw-48,sy+64,g_app.homeIcons[HOME_ICON_DOWNLOAD],32);
 if(g_app.busy||g_app.status[0])
  CenterText(dc,textX,sy+sh-20,textW,g_app.busy?L"Updating hosts…":g_app.status,13,PALE,FALSE);

 const wchar_t *firstLine[]={L"Show DNS request",L"Show help",L"Support the"};
 const wchar_t *secondLine[]={L"log",L"and tips",L"project"};
 const HomeIcon tileIcons[]={HOME_ICON_LOG,HOME_ICON_HELP,HOME_ICON_FAVORITE};
 for(int i=0;i<3;i++){
  int x=g.margin+i*(g.tileW+g.gap),cx=x+g.tileW/2;
  Card(dc,x,g.tileCardY,g.tileW,g.tileH);
  FillCircle(dc,cx,g.tileCardY,21,CARD);
  DrawIconCentered(dc,g_app.homeIcons[tileIcons[i]],cx,g.tileCardY,32);
  CenterText(dc,x,g.tileCardY+34,g.tileW,firstLine[i],15,MUTED,FALSE);
  CenterText(dc,x,g.tileCardY+54,g.tileW,secondLine[i],15,MUTED,FALSE);
 }

 RECT bar={0,UI_Scale(g.barY),w,h};HBRUSH barBrush=CreateSolidBrush(BAR);
 FillRect(dc,&bar,barBrush);DeleteObject(barBrush);
 DrawIconAt(dc,g.margin,g.barY+20,g_app.homeIcons[HOME_ICON_MENU],24);
 DrawIconAt(dc,logicalW-g.margin-72,g.barY+20,g_app.homeIcons[HOME_ICON_SYNC],24);
 DrawIconAt(dc,logicalW-g.margin-36,g.barY+20,g_app.homeIcons[HOME_ICON_PLAYLIST_ADD],24);

 int centerX=logicalW/2,centerY=g.barY-16;
 FillCircle(dc,centerX,centerY+7,37,RGB(8,8,8));
 FillCircle(dc,centerX,centerY,34,RED);
 if(g_app.protectionOn)
  DrawIconCentered(dc,g_app.homeIcons[HOME_ICON_PAUSE],centerX,centerY,24);
 else
  CenterText(dc,centerX-18,centerY-14,36,L"▶",22,FG,TRUE);

 if(g_app.drawerOpen){
  RECT drawer={0,UI_Scale(g.barY-154),w,UI_Scale(g.barY)};HBRUSH drawerBrush=CreateSolidBrush(BAR);
  FillRect(dc,&drawer,drawerBrush);DeleteObject(drawerBrush);
  DrawIconAt(dc,24,g.barY-146,g_app.homeIcons[HOME_ICON_GITHUB],24);
  Text(dc,60,g.barY-144,L"GitHub project",18,FG,FALSE);
  DrawIconAt(dc,24,g.barY-92,g_app.homeIcons[HOME_ICON_SETTINGS],24);
  Text(dc,60,g.barY-90,L"Preferences",18,FG,FALSE);
 }
}
typedef struct SetupGeometry {int headerY,cardY,cardH,margin,gap,cardW;} SetupGeometry;
static SetupGeometry SetupGeo(int w,int h)
{
 SetupGeometry g;
 g.headerY=(int)(h*.25);if(g.headerY<150)g.headerY=150;if(g.headerY>200)g.headerY=200;
 g.cardY=g.headerY+50;g.cardH=300;g.margin=32;g.gap=24;
 g.cardW=(w-2*g.margin-g.gap)/2;
 if(g.cardW<220){g.margin=20;g.gap=16;g.cardW=(w-2*g.margin-g.gap)/2;}
 return g;
}
static void DrawSetup(HDC dc,int pixelW,int pixelH)
{
 int w=UI_Unscale(pixelW),h=UI_Unscale(pixelH);SetupGeometry g=SetupGeo(w,h);
 RECT all={0,0,pixelW,pixelH},header={0,0,pixelW,UI_Scale(g.headerY)};
 HBRUSH background=CreateSolidBrush(BG),primary=CreateSolidBrush(RED);
 FillRect(dc,&all,background);FillRect(dc,&header,primary);
 DeleteObject(background);DeleteObject(primary);
 DrawIconAt(dc,32,38,g_app.logo,52);
 Text(dc,96,44,L"AdAway",29,FG,FALSE);
 Text(dc,98,82,L"Open Source ad blocker",17,PALE,FALSE);
 Text(dc,w-58,18,L"6.1.4",14,PALE,FALSE);
 CenterText(dc,0,g.headerY+14,w,L"Choose a protection method",21,FG,TRUE);

 int left=g.margin,right=g.margin+g.cardW+g.gap;
 Card(dc,left,g.cardY,g.cardW,g.cardH);
 DrawIconCentered(dc,g_app.homeIcons[HOME_ICON_SETTINGS],left+g.cardW/2,g.cardY+54,38);
 CenterText(dc,left+12,g.cardY+84,g.cardW-24,L"Windows hosts file",22,FG,TRUE);
 CenterText(dc,left+20,g.cardY+130,g.cardW-40,L"Blocks domains through the Windows",15,MUTED,FALSE);
 CenterText(dc,left+20,g.cardY+153,g.cardW-40,L"hosts file. Administrator approval",15,MUTED,FALSE);
 CenterText(dc,left+20,g.cardY+176,g.cardW-40,L"is requested only when protection",15,MUTED,FALSE);
 CenterText(dc,left+20,g.cardY+199,g.cardW-40,L"is turned on.",15,MUTED,FALSE);
 CardColor(dc,right,g.cardY,g.cardW,g.cardH,RGB(49,49,49));
 DrawIconCentered(dc,g_app.homeIcons[HOME_ICON_HELP],right+g.cardW/2,g.cardY+54,38);
 CenterText(dc,right+12,g.cardY+84,g.cardW-24,L"VPN mode",22,PALE,TRUE);
 CenterText(dc,right+20,g.cardY+130,g.cardW-40,L"AdAway's VPN service uses Android",15,MUTED,FALSE);
 CenterText(dc,right+20,g.cardY+153,g.cardW-40,L"system APIs. A Windows VPN tunnel",15,MUTED,FALSE);
 CenterText(dc,right+20,g.cardY+176,g.cardW-40,L"driver is not included in this",15,MUTED,FALSE);
 CenterText(dc,right+20,g.cardY+199,g.cardW-40,L"portable C build.",15,MUTED,FALSE);
 CenterText(dc,0,g.cardY+g.cardH+18,w,L"You can reopen this choice later in Preferences.",14,MUTED,FALSE);
}
static void ChooseHostsMethod(HWND hwnd)
{
 g_app.settings.method=METHOD_HOSTS;Settings_Save(&g_app.settings);UI_SetPage(hwnd,PAGE_HOME);
}
static void ExplainVpnUnavailable(HWND hwnd)
{
 MessageBoxW(hwnd,L"AdAway's VPN mode depends on Android's VPN service. A real Windows version needs a Windows tunnel adapter and network-filter driver, which this portable build does not contain. The current build offers the hosts-file method only.",APP_TITLE,MB_ICONINFORMATION);
}
static void HomeClick(HWND hwnd,int x,int y)
{
 if(g_app.busy)return;
 RECT r;GetClientRect(hwnd,&r);
 int width=UI_Unscale(r.right),height=UI_Unscale(r.bottom);
 x=UI_Unscale(x);y=UI_Unscale(y);
 HomeGeometry g=HomeGeo(width,height);
 int centerX=width/2,centerY=g.barY-16;
 if(x>centerX-42&&x<centerX+42&&y>centerY-42&&y<centerY+42){
  if(g_app.protectionOn)UI_StartRestore(hwnd);
  else UI_StartApply(hwnd);
  InvalidateRect(hwnd,NULL,TRUE);
  return;
 }
 if(y>=g.barY){
  if(x<90){g_app.drawerOpen=!g_app.drawerOpen;InvalidateRect(hwnd,NULL,TRUE);}
  else if(x>width-104){if(x>width-52)MessageBoxW(hwnd,L"Windows hosts-file mode does not collect DNS request logs.",APP_TITLE,MB_ICONINFORMATION);else UI_StartApply(hwnd);}
  return;
 }
 if(g_app.drawerOpen&&y>=g.barY-154){if(y<g.barY-96)ShellExecuteW(hwnd,L"open",L"https://github.com/AdAway/AdAway",NULL,NULL,SW_SHOWNORMAL);else UI_SetPage(hwnd,PAGE_PREFERENCES);g_app.drawerOpen=FALSE;return;}
 if(y>=g.statY&&y<=g.statY+g.statH+18){UI_SetPage(hwnd,PAGE_RULES);return;}if(y>=g.sourceY&&y<=g.sourceY+g.sourceH){if(x>width-72)UI_StartApply(hwnd);else UI_SetPage(hwnd,PAGE_SOURCES);return;}
 if(y>=g.tileCardY-22&&y<=g.tileCardY+g.tileH+16){if(x<g.margin+g.tileW){MessageBoxW(hwnd,L"Windows hosts-file mode does not collect DNS request logs.",APP_TITLE,MB_ICONINFORMATION);}else if(x<g.margin+2*(g.tileW+g.gap)){ShellExecuteW(hwnd,L"open",L"https://github.com/AdAway/AdAway/wiki",NULL,NULL,SW_SHOWNORMAL);}else ShellExecuteW(hwnd,L"open",L"https://adaway.org/#support",NULL,NULL,SW_SHOWNORMAL);}
}
static void SaveEdits(void)
{
 if(g_app.page==PAGE_SOURCES&&g_app.selectedSource>=0&&g_app.selectedSource<g_app.settings.sourceCount){
  HostSource*s=&g_app.settings.sources[g_app.selectedSource];
  if(IsWindow(g_app.sourceNameEdit))GetWindowTextW(g_app.sourceNameEdit,s->name,MAX_SOURCE_NAME);
  if(IsWindow(g_app.sourceUrlEdit))GetWindowTextW(g_app.sourceUrlEdit,s->url,MAX_SOURCE_URL);
 }
 if(g_app.page==PAGE_RULES){
  if(IsWindow(g_app.allowEdit))GetWindowTextW(g_app.allowEdit,g_app.settings.allowedText,MAX_RULE_TEXT);
  if(IsWindow(g_app.blockEdit))GetWindowTextW(g_app.blockEdit,g_app.settings.blockedText,MAX_RULE_TEXT);
  Settings_SaveRuleFiles(&g_app.settings);
 }
 Settings_Save(&g_app.settings);
}
static void DrawOwnerButton(const DRAWITEMSTRUCT *item)
{
 RECT r=item->rcItem;int id=GetDlgCtrlID(item->hwndItem);
 COLORREF color=id==ID_CHOOSE_METHOD?RED:CARD;
 if(item->itemState&ODS_DISABLED)color=RGB(48,48,48);
 else if(item->itemState&ODS_SELECTED)color=RGB(140,24,24);
 else if(item->itemState&ODS_HOTLIGHT)color=id==ID_CHOOSE_METHOD?RGB(205,40,40):RGB(82,82,82);
 HBRUSH brush=CreateSolidBrush(color);HPEN pen=CreatePen(PS_NULL,0,color);
 HGDIOBJ oldBrush=SelectObject(item->hDC,brush),oldPen=SelectObject(item->hDC,pen);
 RoundRect(item->hDC,r.left+1,r.top+1,r.right-1,r.bottom-1,UI_Scale(10),UI_Scale(10));
 SelectObject(item->hDC,oldBrush);SelectObject(item->hDC,oldPen);DeleteObject(brush);DeleteObject(pen);
 wchar_t label[256];GetWindowTextW(item->hwndItem,label,256);
 HFONT font=(HFONT)SendMessageW(item->hwndItem,WM_GETFONT,0,0);HGDIOBJ oldFont=font?SelectObject(item->hDC,font):NULL;
 SetBkMode(item->hDC,TRANSPARENT);SetTextColor(item->hDC,(item->itemState&ODS_DISABLED)?MUTED:FG);
 DrawTextW(item->hDC,label,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
 if(oldFont)SelectObject(item->hDC,oldFont);
 if(item->itemState&ODS_FOCUS){InflateRect(&r,-UI_Scale(5),-UI_Scale(5));DrawFocusRect(item->hDC,&r);}
}
LRESULT CALLBACK MainWndProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp)
{
 switch(msg){
  case WM_CREATE:
   g_uiDpi=QueryWindowDpi(hwnd);UpdateAppFont();g_app.page=g_app.settings.method==METHOD_UNSET?PAGE_SETUP:PAGE_HOME;
   g_app.selectedSource=-1;g_app.window=hwnd;g_app.editBrush=CreateSolidBrush(RGB(36,36,36));Layout(hwnd);return 0;
  case WM_GETMINMAXINFO:{MINMAXINFO*mi=(MINMAXINFO*)lp;mi->ptMinTrackSize.x=UI_Scale(720);mi->ptMinTrackSize.y=UI_Scale(650);return 0;}
  case WM_DPICHANGED:{g_uiDpi=LOWORD(wp);UpdateAppFont();RECT*next=(RECT*)lp;SetWindowPos(hwnd,NULL,next->left,next->top,next->right-next->left,next->bottom-next->top,SWP_NOZORDER|SWP_NOACTIVATE);Layout(hwnd);InvalidateRect(hwnd,NULL,TRUE);return 0;}
  case WM_ERASEBKGND:return 1;
  case WM_SIZE:Layout(hwnd);InvalidateRect(hwnd,NULL,TRUE);return 0;
  case WM_CTLCOLOREDIT:
  case WM_CTLCOLORLISTBOX:{HDC dc=(HDC)wp;SetTextColor(dc,FG);SetBkColor(dc,RGB(36,36,36));return (LRESULT)(g_app.editBrush?g_app.editBrush:GetStockObject(DKGRAY_BRUSH));}
  case WM_DRAWITEM:{const DRAWITEMSTRUCT*item=(const DRAWITEMSTRUCT*)lp;if(item&&item->CtlType==ODT_BUTTON){DrawOwnerButton(item);return TRUE;}break;}
  case WM_PAINT:{
   PAINTSTRUCT ps;HDC dc=BeginPaint(hwnd,&ps);RECT r;GetClientRect(hwnd,&r);
   int width=UI_Unscale(r.right),height=UI_Unscale(r.bottom);
   if(g_app.page==PAGE_HOME)DrawHome(dc,r.right,r.bottom);
   else if(g_app.page==PAGE_SETUP)DrawSetup(dc,r.right,r.bottom);
   else{
    HBRUSH brush=CreateSolidBrush(BG);FillRect(dc,&r,brush);DeleteObject(brush);
    Text(dc,24,22,L"‹  AdAway",20,FG,TRUE);
    if(g_app.page==PAGE_SOURCES){
     int listH=height-390;if(listH<180)listH=180;if(listH>360)listH=360;int detailsY=132+listH+16;
     Text(dc,24,68,L"Hosts sources",22,FG,TRUE);Text(dc,24,102,L"Choose lists to include, then return to Overview and apply.",14,MUTED,FALSE);
     Text(dc,24,detailsY,L"Source name",13,MUTED,FALSE);Text(dc,24,detailsY+40,L"Source URL",13,MUTED,FALSE);
    }else if(g_app.page==PAGE_RULES){
     int editH=(height-230)/2;if(editH<120)editH=120;int secondLabel=112+editH+18;
     Text(dc,24,60,L"Allow list — one domain per line",17,FG,TRUE);
     Text(dc,24,secondLabel,L"Block list — one domain per line",13,MUTED,FALSE);
    }else{
     Card(dc,24,112,width-48,112);Text(dc,24,68,L"Preferences",22,FG,TRUE);
     Text(dc,44,132,L"Protection method",17,FG,TRUE);
     Text(dc,44,166,g_app.settings.method==METHOD_HOSTS?L"Windows hosts file (administrator approval when needed)":L"Not selected",15,MUTED,FALSE);
     Text(dc,24,230,L"Ctrl+1 Overview  ·  Ctrl+2 Sources  ·  Ctrl+3 Lists",13,MUTED,FALSE);
     Text(dc,24,252,L"Ctrl+4 Settings  ·  Ctrl+R Update  ·  Ctrl+S Save",13,MUTED,FALSE);
    }
   }
   EndPaint(hwnd,&ps);return 0;
  }
  case WM_LBUTTONUP:
   if(g_app.page==PAGE_HOME){HomeClick(hwnd,GET_X_LPARAM(lp),GET_Y_LPARAM(lp));return 0;}
   if(g_app.page!=PAGE_SETUP&&GET_Y_LPARAM(lp)<UI_Scale(52)){UI_SetPage(hwnd,PAGE_HOME);return 0;}
   break;
  case WM_COMMAND:{
   int id=LOWORD(wp);
   if(g_app.page==PAGE_SETUP&&id!=ID_CHOOSE_METHOD&&id!=ID_VPN_METHOD)return 0;
   if(id==ID_HOME){UI_SetPage(hwnd,PAGE_HOME);return 0;}
   if(id==ID_SOURCES){UI_SetPage(hwnd,PAGE_SOURCES);return 0;}
   if(id==ID_RULES){UI_SetPage(hwnd,PAGE_RULES);return 0;}
   if(id==ID_PREFERENCES){UI_SetPage(hwnd,PAGE_PREFERENCES);return 0;}
   if(id==ID_APPLY){SaveEdits();UI_StartApply(hwnd);return 0;}
   if(id==ID_CHOOSE_METHOD){if(g_app.page==PAGE_SETUP)ChooseHostsMethod(hwnd);else UI_SetPage(hwnd,PAGE_SETUP);return 0;}
   if(id==ID_VPN_METHOD){ExplainVpnUnavailable(hwnd);return 0;}
   if(id==ID_RESTORE){UI_StartRestore(hwnd);return 0;}
   if(id==ID_SAVE){SaveEdits();wcscpy_s(g_app.status,256,L"Changes saved.");InvalidateRect(hwnd,NULL,TRUE);return 0;}
   if(id==ID_ADD){
    SaveEdits();
    if(g_app.settings.sourceCount<MAX_SOURCES){int i=g_app.settings.sourceCount++;HostSource*s=&g_app.settings.sources[i];
     wcscpy_s(s->name,MAX_SOURCE_NAME,L"New hosts source");wcscpy_s(s->url,MAX_SOURCE_URL,L"https://");s->enabled=TRUE;g_app.selectedSource=i;
     Settings_Save(&g_app.settings);ClearControls(hwnd);Layout(hwnd);InvalidateRect(hwnd,NULL,TRUE);
    }else MessageBoxW(hwnd,L"The maximum of 16 host sources has been reached.",APP_TITLE,MB_ICONINFORMATION);
    return 0;
   }
   if(id==ID_TOGGLE_SOURCE&&g_app.selectedSource>=0&&g_app.selectedSource<g_app.settings.sourceCount){
    SaveEdits();g_app.settings.sources[g_app.selectedSource].enabled=!g_app.settings.sources[g_app.selectedSource].enabled;Settings_Save(&g_app.settings);
    ClearControls(hwnd);Layout(hwnd);InvalidateRect(hwnd,NULL,TRUE);return 0;
   }
   if(id==1&&HIWORD(wp)==LBN_SELCHANGE){
    SaveEdits();g_app.selectedSource=(int)SendMessageW(g_app.sourceList,LB_GETCURSEL,0,0);
    if(g_app.selectedSource>=0){HostSource*s=&g_app.settings.sources[g_app.selectedSource];SetWindowTextW(g_app.sourceNameEdit,s->name);SetWindowTextW(g_app.sourceUrlEdit,s->url);}
    return 0;
   }
   break;
  }
  case WM_APP_DONE:{
   WorkerData*d=(WorkerData*)lp;g_app.busy=FALSE;
   if(d->result.success){
    if(d->restore){g_app.protectionOn=FALSE;g_app.blockedCount=g_app.allowedCount=g_app.redirectedCount=0;g_app.updatedSources=0;wcscpy_s(g_app.status,256,L"Original hosts file restored.");}
    else{g_app.blockedCount=d->result.blockedCount;g_app.allowedCount=d->result.allowedCount;g_app.redirectedCount=d->result.redirectedCount;g_app.updatedSources=d->result.updatedSources;g_app.protectionOn=TRUE;wcscpy_s(g_app.status,256,L"Protection updated successfully.");}
   }else{wcsncpy_s(g_app.status,256,d->result.message,_TRUNCATE);MessageBoxW(hwnd,d->result.message,APP_TITLE,MB_ICONWARNING);}
   FreeWorkerData(d);InvalidateRect(hwnd,NULL,TRUE);return 0;
  }
  case WM_CLOSE:
   if(g_app.busy){MessageBoxW(hwnd,L"Please wait for the hosts-file operation to finish before closing AdAway.",APP_TITLE,MB_ICONINFORMATION);return 0;}
   SaveEdits();DestroyWindow(hwnd);return 0;
  case WM_DESTROY:
   Settings_Save(&g_app.settings);if(g_app.editBrush){DeleteObject(g_app.editBrush);g_app.editBrush=NULL;}
   g_app.window=NULL;PostQuitMessage(0);return 0;
 }
 return DefWindowProcW(hwnd,msg,wp,lp);
}
