#include "app.h"
#include <commctrl.h>
#include <shellapi.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <windowsx.h>

#define ID_HOME 1001
#define ID_SOURCES 1002
#define ID_RULES 1003
#define ID_APPLY 1004
#define ID_RESTORE 1005
#define ID_ADD 1006
#define ID_SAVE 1007
#define ID_TOGGLE_SOURCE 1008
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
void UI_InitDpi(void)
{
 HDC dc=GetDC(NULL);if(!dc)return;
 int dpi=GetDeviceCaps(dc,LOGPIXELSX);ReleaseDC(NULL,dc);
 if(dpi>0)g_uiDpi=(UINT)dpi;
}
static HWND Add(HWND parent, const wchar_t *klass, const wchar_t *text, DWORD style, int id)
{ return CreateWindowExW(0, klass, text, WS_CHILD|WS_VISIBLE|style, 0,0,UI_Scale(10),UI_Scale(10),parent,(HMENU)(INT_PTR)id,GetModuleHandleW(NULL),NULL); }
static void Place(HWND h,int x,int y,int w,int height){if(h)MoveWindow(h,UI_Scale(x),UI_Scale(y),UI_Scale(w),UI_Scale(height),TRUE);}
static void SaveEdits(void);
static void Text(HDC dc,int x,int y,const wchar_t *s,int size,COLORREF color,BOOL bold)
{ size=UI_Scale(size);HFONT f=CreateFontW(-size,0,0,0,bold?FW_BOLD:FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI"); HFONT old=SelectObject(dc,f); SetBkMode(dc,TRANSPARENT); SetTextColor(dc,color); TextOutW(dc,UI_Scale(x),UI_Scale(y),s,(int)wcslen(s)); SelectObject(dc,old); DeleteObject(f); }
static void LabelNow(HWND hwnd,int x,int y,const wchar_t *s){HDC dc=GetDC(hwnd);Text(dc,x,y,s,15,MUTED,FALSE);ReleaseDC(hwnd,dc);}
static void Card(HDC dc,int x,int y,int w,int h){x=UI_Scale(x);y=UI_Scale(y);w=UI_Scale(w);h=UI_Scale(h);HBRUSH b=CreateSolidBrush(CARD);HPEN p=CreatePen(PS_NULL,0,CARD);HGDIOBJ ob=SelectObject(dc,b),op=SelectObject(dc,p);RoundRect(dc,x,y,x+w,y+h,UI_Scale(16),UI_Scale(16));SelectObject(dc,ob);SelectObject(dc,op);DeleteObject(b);DeleteObject(p);}
static void CenterText(HDC dc,int x,int y,int w,const wchar_t*s,int size,COLORREF color,BOOL bold){x=UI_Scale(x);y=UI_Scale(y);w=UI_Scale(w);size=UI_Scale(size);SIZE z;HFONT f=CreateFontW(-size,0,0,0,bold?FW_BOLD:FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");HFONT old=SelectObject(dc,f);GetTextExtentPoint32W(dc,s,(int)wcslen(s),&z);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,color);TextOutW(dc,x+(w-z.cx)/2,y,s,(int)wcslen(s));SelectObject(dc,old);DeleteObject(f);}
static void ClearControls(HWND hwnd){HWND c=GetWindow(hwnd,GW_CHILD);while(c){HWND next=GetWindow(c,GW_HWNDNEXT);DestroyWindow(c);c=next;}g_app.sourceList=g_app.sourceNameEdit=g_app.sourceUrlEdit=g_app.allowEdit=g_app.blockEdit=NULL;}
static void Layout(HWND hwnd)
{
 RECT r;GetClientRect(hwnd,&r);int w=UI_Unscale(r.right),h=UI_Unscale(r.bottom),p=24; ClearControls(hwnd);
 if(g_app.page==PAGE_HOME){
  /* The official AdAway home screen is drawn in WM_PAINT. */
 } else if(g_app.page==PAGE_SOURCES){
  HWND back=Add(hwnd,L"BUTTON",L"‹  Overview",BS_PUSHBUTTON,ID_HOME);Place(back,p,12,130,34);
   g_app.sourceList=Add(hwnd,L"LISTBOX",L"",LBS_NOTIFY|WS_VSCROLL|WS_BORDER,1);Place(g_app.sourceList,p,108,w-2*p,280);
  for(int i=0;i<g_app.settings.sourceCount;i++){wchar_t row[300];_snwprintf_s(row,300,_TRUNCATE,L"%s%s  —  %s",g_app.settings.sources[i].enabled?L"☑  ":L"☐  ",g_app.settings.sources[i].name,g_app.settings.sources[i].url);SendMessageW(g_app.sourceList,LB_ADDSTRING,0,(LPARAM)row);}
   LabelNow(hwnd,p,402,L"Select a source, then edit its details");
   g_app.sourceNameEdit=Add(hwnd,L"EDIT",L"",ES_AUTOHSCROLL|WS_BORDER,2);Place(g_app.sourceNameEdit,p,432,w-2*p,32);
   g_app.sourceUrlEdit=Add(hwnd,L"EDIT",L"",ES_AUTOHSCROLL|WS_BORDER,3);Place(g_app.sourceUrlEdit,p,474,w-2*p,32);
   HWND add=Add(hwnd,L"BUTTON",L"Add source",BS_PUSHBUTTON,ID_ADD);Place(add,p,520,150,38);
   HWND save=Add(hwnd,L"BUTTON",L"Save source",BS_PUSHBUTTON,ID_SAVE);Place(save,p+160,520,150,38);
   HWND toggle=Add(hwnd,L"BUTTON",L"Enable / disable",BS_PUSHBUTTON,ID_TOGGLE_SOURCE);Place(toggle,p+320,520,160,38);
 } else if(g_app.page==PAGE_RULES) {
  HWND back=Add(hwnd,L"BUTTON",L"‹  Overview",BS_PUSHBUTTON,ID_HOME);Place(back,p,12,130,34);
  {HDC dc=GetDC(hwnd);Text(dc,p,62,L"Allowed domains (one per line)",16,FG,TRUE);ReleaseDC(hwnd,dc);}
  g_app.allowEdit=Add(hwnd,L"EDIT",g_app.settings.allowedText,ES_MULTILINE|ES_AUTOVSCROLL|WS_VSCROLL|WS_BORDER,4);Place(g_app.allowEdit,p,88,w-2*p,(h-170)/2);
  {HDC dc=GetDC(hwnd);Text(dc,p,100+(h-170)/2,L"Blocked domains (one per line)",16,FG,TRUE);ReleaseDC(hwnd,dc);}
  g_app.blockEdit=Add(hwnd,L"EDIT",g_app.settings.blockedText,ES_MULTILINE|ES_AUTOVSCROLL|WS_VSCROLL|WS_BORDER,5);Place(g_app.blockEdit,p,126+(h-170)/2,w-2*p,(h-170)/2);
  HWND save=Add(hwnd,L"BUTTON",L"Save lists",BS_PUSHBUTTON,ID_SAVE);Place(save,p,h-48,w-2*p,38);
 } else {
   HWND back=Add(hwnd,L"BUTTON",L"‹  AdAway",BS_PUSHBUTTON,ID_HOME);Place(back,p,12,130,34);
   HWND restore=Add(hwnd,L"BUTTON",L"Restore original hosts file",BS_PUSHBUTTON,ID_RESTORE);Place(restore,p,240,w-2*p,44);
 }
}
void UI_Refresh(HWND hwnd){InvalidateRect(hwnd,NULL,TRUE);}
void UI_SetPage(HWND hwnd,AppPage page){g_app.drawerOpen=FALSE;g_app.page=page;Layout(hwnd);InvalidateRect(hwnd,NULL,TRUE);}
void UI_UpdateControls(HWND hwnd){(void)hwnd;}
typedef struct WorkerData {ApplyResult result;RuleSet blocked,allowed,redirected;} WorkerData;
static DWORD WINAPI ApplyWorker(void *arg){WorkerData *d=(WorkerData*)arg;RuleSet_Init(&d->blocked);RuleSet_Init(&d->allowed);RuleSet_Init(&d->redirected);if(Blocklist_Build(&g_app.settings,&d->blocked,&d->allowed,&d->redirected,&d->result)){if(!Hosts_Apply(&g_app.settings,&d->blocked,&d->allowed,&d->redirected)){d->result.success=FALSE;wcscpy_s(d->result.message,512,L"Could not update the Windows hosts file. Run AdAway as administrator.");}else d->result.success=TRUE;}PostMessageW(g_app.window,WM_APP_DONE,0,(LPARAM)d);return 0;}
void UI_StartApply(HWND hwnd){if(g_app.busy)return;g_app.busy=TRUE;wcscpy_s(g_app.status,256,L"Updating host sources…");InvalidateRect(hwnd,NULL,TRUE);WorkerData*d=calloc(1,sizeof(*d));if(!d){g_app.busy=FALSE;return;}HANDLE t=CreateThread(NULL,0,ApplyWorker,d,0,NULL);if(t)CloseHandle(t);else{free(d);g_app.busy=FALSE;}}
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
static void HomeClick(HWND hwnd,int x,int y)
{
 RECT r;GetClientRect(hwnd,&r);
 int width=UI_Unscale(r.right),height=UI_Unscale(r.bottom);
 x=UI_Unscale(x);y=UI_Unscale(y);
 HomeGeometry g=HomeGeo(width,height);
 int centerX=width/2,centerY=g.barY-16;
 if(x>centerX-42&&x<centerX+42&&y>centerY-42&&y<centerY+42){
  if(g_app.protectionOn){if(Hosts_Restore(&g_app.settings)){g_app.protectionOn=FALSE;g_app.blockedCount=g_app.allowedCount=g_app.redirectedCount=0;wcscpy_s(g_app.status,256,L"Protection paused.");}else MessageBoxW(hwnd,L"Could not restore the hosts backup.",APP_TITLE,MB_ICONERROR);}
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
static void SaveEdits(void){if(g_app.page==PAGE_SOURCES&&g_app.selectedSource>=0&&g_app.selectedSource<g_app.settings.sourceCount){HostSource*s=&g_app.settings.sources[g_app.selectedSource];GetWindowTextW(g_app.sourceNameEdit,s->name,MAX_SOURCE_NAME);GetWindowTextW(g_app.sourceUrlEdit,s->url,MAX_SOURCE_URL);}if(g_app.page==PAGE_RULES){GetWindowTextW(g_app.allowEdit,g_app.settings.allowedText,MAX_RULE_TEXT);GetWindowTextW(g_app.blockEdit,g_app.settings.blockedText,MAX_RULE_TEXT);Settings_SaveRuleFiles(&g_app.settings);}Settings_Save(&g_app.settings);}
LRESULT CALLBACK MainWndProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp)
{
 switch(msg){case WM_CREATE:g_uiDpi=QueryWindowDpi(hwnd);g_app.font=GetStockObject(DEFAULT_GUI_FONT);g_app.page=PAGE_HOME;g_app.selectedSource=-1;Layout(hwnd);return 0;
 case WM_GETMINMAXINFO:{MINMAXINFO*mi=(MINMAXINFO*)lp;mi->ptMinTrackSize.x=UI_Scale(720);mi->ptMinTrackSize.y=UI_Scale(680);return 0;}
 case WM_DPICHANGED:{g_uiDpi=LOWORD(wp);RECT*next=(RECT*)lp;SetWindowPos(hwnd,NULL,next->left,next->top,next->right-next->left,next->bottom-next->top,SWP_NOZORDER|SWP_NOACTIVATE);Layout(hwnd);InvalidateRect(hwnd,NULL,TRUE);return 0;}
 case WM_ERASEBKGND:return 1;
 case WM_SIZE:if(g_app.page==PAGE_RULES||g_app.page==PAGE_SOURCES)SaveEdits();Layout(hwnd);InvalidateRect(hwnd,NULL,TRUE);return 0;
 case WM_PAINT:{PAINTSTRUCT ps;HDC dc=BeginPaint(hwnd,&ps);RECT r;GetClientRect(hwnd,&r);if(g_app.page==PAGE_HOME){DrawHome(dc,r.right,r.bottom);}else{HBRUSH b=CreateSolidBrush(BG);FillRect(dc,&r,b);DeleteObject(b);Text(dc,24,22,L"‹  AdAway",20,FG,TRUE);if(g_app.page==PAGE_SOURCES){Text(dc,24,68,L"Hosts sources",22,FG,TRUE);Text(dc,24,102,L"Select sources to include, then return to Overview and apply.",14,MUTED,FALSE);}else if(g_app.page==PAGE_RULES){Text(dc,24,68,L"Your lists",22,FG,TRUE);}else{Text(dc,24,68,L"Preferences",22,FG,TRUE);Card(dc,24,112,UI_Unscale(r.right)-48,108);Text(dc,44,130,L"Hosts installation",18,FG,TRUE);Text(dc,44,164,L"Windows hosts file",15,MUTED,FALSE);Text(dc,44,188,L"Restore the saved original file",15,MUTED,FALSE);}}EndPaint(hwnd,&ps);return 0;}
 case WM_LBUTTONUP:if(g_app.page==PAGE_HOME){HomeClick(hwnd,GET_X_LPARAM(lp),GET_Y_LPARAM(lp));return 0;}if(GET_Y_LPARAM(lp)<UI_Scale(52)){UI_SetPage(hwnd,PAGE_HOME);return 0;}break;
 case WM_COMMAND:{int id=LOWORD(wp);if(id==ID_HOME){SaveEdits();UI_SetPage(hwnd,PAGE_HOME);return 0;}if(id==ID_SOURCES){SaveEdits();UI_SetPage(hwnd,PAGE_SOURCES);return 0;}if(id==ID_RULES){SaveEdits();UI_SetPage(hwnd,PAGE_RULES);return 0;}if(id==ID_APPLY){SaveEdits();UI_StartApply(hwnd);return 0;}if(id==ID_RESTORE){if(Hosts_Restore(&g_app.settings)){g_app.protectionOn=FALSE;g_app.blockedCount=g_app.allowedCount=g_app.redirectedCount=0;wcscpy_s(g_app.status,256,L"Original hosts file restored.");}else MessageBoxW(hwnd,L"Could not restore the backup hosts file.",APP_TITLE,MB_ICONERROR);InvalidateRect(hwnd,NULL,TRUE);return 0;}if(id==ID_SAVE){SaveEdits();UI_SetPage(hwnd,g_app.page);return 0;}if(id==ID_ADD){SaveEdits();if(g_app.settings.sourceCount<MAX_SOURCES){int i=g_app.settings.sourceCount++;HostSource*s=&g_app.settings.sources[i];wcscpy_s(s->name,MAX_SOURCE_NAME,L"New hosts source");wcscpy_s(s->url,MAX_SOURCE_URL,L"https://");s->enabled=TRUE;g_app.selectedSource=i;Settings_Save(&g_app.settings);Layout(hwnd);}return 0;}if(id==ID_TOGGLE_SOURCE&&g_app.selectedSource>=0&&g_app.selectedSource<g_app.settings.sourceCount){SaveEdits();g_app.settings.sources[g_app.selectedSource].enabled=!g_app.settings.sources[g_app.selectedSource].enabled;Settings_Save(&g_app.settings);UI_SetPage(hwnd,PAGE_SOURCES);return 0;}if(id==1&&HIWORD(wp)==LBN_SELCHANGE){SaveEdits();g_app.selectedSource=(int)SendMessageW(g_app.sourceList,LB_GETCURSEL,0,0);if(g_app.selectedSource>=0){HostSource*s=&g_app.settings.sources[g_app.selectedSource];SetWindowTextW(g_app.sourceNameEdit,s->name);SetWindowTextW(g_app.sourceUrlEdit,s->url);}return 0;}break;}
 case WM_APP_DONE:{WorkerData*d=(WorkerData*)lp;g_app.busy=FALSE;if(d->result.success){g_app.blockedCount=d->result.blockedCount;g_app.allowedCount=d->result.allowedCount;g_app.redirectedCount=d->result.redirectedCount;g_app.updatedSources=d->result.updatedSources;g_app.protectionOn=TRUE;wcscpy_s(g_app.status,256,L"Protection updated successfully.");}else{wcsncpy_s(g_app.status,256,d->result.message,_TRUNCATE);MessageBoxW(hwnd,d->result.message,APP_TITLE,MB_ICONWARNING);}RuleSet_Free(&d->blocked);RuleSet_Free(&d->allowed);RuleSet_Free(&d->redirected);free(d);InvalidateRect(hwnd,NULL,TRUE);return 0;}
 case WM_DESTROY:Settings_Save(&g_app.settings);PostQuitMessage(0);return 0;}
 return DefWindowProcW(hwnd,msg,wp,lp);
}
