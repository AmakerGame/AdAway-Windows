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
static HWND Add(HWND parent, const wchar_t *klass, const wchar_t *text, DWORD style, int id)
{ return CreateWindowExW(0, klass, text, WS_CHILD|WS_VISIBLE|style, 0,0,10,10,parent,(HMENU)(INT_PTR)id,GetModuleHandleW(NULL),NULL); }
static void Place(HWND h,int x,int y,int w,int height){if(h)MoveWindow(h,x,y,w,height,TRUE);}
static void SaveEdits(void);
static void Text(HDC dc,int x,int y,const wchar_t *s,int size,COLORREF color,BOOL bold)
{ HFONT f=CreateFontW(-size,0,0,0,bold?FW_BOLD:FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI"); HFONT old=SelectObject(dc,f); SetBkMode(dc,TRANSPARENT); SetTextColor(dc,color); TextOutW(dc,x,y,s,(int)wcslen(s)); SelectObject(dc,old); DeleteObject(f); }
static void LabelNow(HWND hwnd,int x,int y,const wchar_t *s){HDC dc=GetDC(hwnd);Text(dc,x,y,s,15,MUTED,FALSE);ReleaseDC(hwnd,dc);}
static void Card(HDC dc,int x,int y,int w,int h){HBRUSH b=CreateSolidBrush(CARD);HPEN p=CreatePen(PS_NULL,0,CARD);HGDIOBJ ob=SelectObject(dc,b),op=SelectObject(dc,p);RoundRect(dc,x,y,x+w,y+h,16,16);SelectObject(dc,ob);SelectObject(dc,op);DeleteObject(b);DeleteObject(p);}
static void CenterText(HDC dc,int x,int y,int w,const wchar_t*s,int size,COLORREF color,BOOL bold){SIZE z;HFONT f=CreateFontW(-size,0,0,0,bold?FW_BOLD:FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");HFONT old=SelectObject(dc,f);GetTextExtentPoint32W(dc,s,(int)wcslen(s),&z);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,color);TextOutW(dc,x+(w-z.cx)/2,y,s,(int)wcslen(s));SelectObject(dc,old);DeleteObject(f);}
static void Ring(HDC dc,int cx,int cy,int radius,COLORREF color,int width){HPEN p=CreatePen(PS_SOLID,width,color);HGDIOBJ old=SelectObject(dc,p);HGDIOBJ br=SelectObject(dc,GetStockObject(HOLLOW_BRUSH));Ellipse(dc,cx-radius,cy-radius,cx+radius,cy+radius);SelectObject(dc,br);SelectObject(dc,old);DeleteObject(p);}
static void ClearControls(HWND hwnd){HWND c=GetWindow(hwnd,GW_CHILD);while(c){HWND next=GetWindow(c,GW_HWNDNEXT);DestroyWindow(c);c=next;}g_app.sourceList=g_app.sourceNameEdit=g_app.sourceUrlEdit=g_app.allowEdit=g_app.blockEdit=NULL;}
static void Layout(HWND hwnd)
{
 RECT r;GetClientRect(hwnd,&r);int w=r.right,h=r.bottom,p=24; ClearControls(hwnd);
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
 HomeGeometry g={0};g.area=h;g.barY=h-64;
 /* Keep Android's 25% header and card spacing, while card contents stay
    readable at ordinary desktop window sizes. */
 g.header=(int)(h*.25);g.statH=96;g.statY=g.header-g.statH/2;
 g.sourceH=132;g.sourceY=g.statY+g.statH+24;
 g.tileH=80;g.tileY=g.sourceY+g.sourceH+34;g.tileCardY=g.tileY;
 g.margin=24;if(w<760)g.margin=20;
 int inner=w-2*g.margin;if(inner<300)inner=300;
 /* The official layout gives each spacer one fifth of a card's width. */
 g.gap=(int)(inner*(.2/3.4));g.tileW=(inner-2*g.gap)/3;
 return g;
}
static void DrawHome(HDC dc,HWND hwnd,int w,int h)
{
 HomeGeometry g=HomeGeo(w,h);RECT all={0,0,w,h},red={0,0,w,g.header};HBRUSH bg=CreateSolidBrush(BG),rh=CreateSolidBrush(RED);FillRect(dc,&all,bg);FillRect(dc,&red,rh);DeleteObject(bg);DeleteObject(rh);
 SetBkMode(dc,TRANSPARENT);SetTextColor(dc,PALE);Text(dc,w-58,18,L"6.1.4",14,PALE,FALSE);
 if(g_app.logo)DrawIconEx(dc,g.margin+18,(int)(g.header*.38),g_app.logo,76,76,0,NULL,DI_NORMAL);
 Text(dc,g.margin+116,(int)(g.header*.38),L"AdAway",27,FG,FALSE);Text(dc,g.margin+116,(int)(g.header*.50),L"Open Source ad blocker",20,PALE,FALSE);
 const wchar_t*labels[]={L"Blocked",L"Allowed",L"Redirected"};size_t nums[]={g_app.blockedCount,g_app.allowedCount,g_app.redirectedCount};
  COLORREF tint[]={RGB(239,154,154),RGB(128,203,196),RGB(159,168,218)};for(int i=0;i<3;i++){int x=g.margin+i*(g.tileW+g.gap),cx=x+g.tileW/2;Card(dc,x,g.statY,g.tileW,g.statH);Ring(dc,cx,g.statY,17,tint[i],3);HPEN ip=CreatePen(PS_SOLID,3,tint[i]);HGDIOBJ io=SelectObject(dc,ip);if(i==0){MoveToEx(dc,cx-9,g.statY+9,NULL);LineTo(dc,cx+9,g.statY-9);}else if(i==1){MoveToEx(dc,cx-9,g.statY,NULL);LineTo(dc,cx-2,g.statY+7);LineTo(dc,cx+11,g.statY-8);}else{MoveToEx(dc,cx-10,g.statY+4,NULL);LineTo(dc,cx+8,g.statY+4);LineTo(dc,cx+3,g.statY-1);MoveToEx(dc,cx+8,g.statY+4,NULL);LineTo(dc,cx+3,g.statY+9);MoveToEx(dc,cx+9,g.statY-4,NULL);LineTo(dc,cx-9,g.statY-4);LineTo(dc,cx-4,g.statY-9);MoveToEx(dc,cx-9,g.statY-4,NULL);LineTo(dc,cx-4,g.statY+1);}SelectObject(dc,io);DeleteObject(ip);wchar_t n[32];_snwprintf_s(n,32,_TRUNCATE,L"%zu",nums[i]);CenterText(dc,x,g.statY+27,g.tileW,n,29,FG,TRUE);CenterText(dc,x,g.statY+65,g.tileW,labels[i],19,MUTED,FALSE);}
 int sx=g.margin,sw=w-2*g.margin,sy=g.sourceY,sh=g.sourceH;Card(dc,sx,sy,sw,sh);
 /* AdAway's source-book mark and source update actions. */
 HBRUSH ink=CreateSolidBrush(PALE);HPEN pen=CreatePen(PS_SOLID,4,PALE);HGDIOBJ ob=SelectObject(dc,ink),op=SelectObject(dc,pen);RoundRect(dc,sx+57,sy+41,sx+101,sy+83,8,8);Rectangle(dc,sx+48,sy+51,sx+91,sy+91);SelectObject(dc,ob);SelectObject(dc,op);DeleteObject(ink);DeleteObject(pen);
 int textX=sx+119,textW=sw-190;wchar_t count[100],outdated[100];int enabled=0;for(int i=0;i<g_app.settings.sourceCount;i++)if(g_app.settings.sources[i].enabled)enabled++;_snwprintf_s(count,100,_TRUNCATE,L"%d up-to-date source%s",g_app.updatedSources,g_app.updatedSources==1?L"":L"s");int stale=enabled-g_app.updatedSources;if(stale<0)stale=0;_snwprintf_s(outdated,100,_TRUNCATE,L"%d outdated source%s",stale,stale==1?L"":L"s");CenterText(dc,textX,sy+31,textW,count,18,MUTED,FALSE);CenterText(dc,textX,sy+81,textW,outdated,18,MUTED,FALSE);
 /* Sync and download glyphs follow the official AdAway source card. */
 int rx=sx+sw-40,cy=sy+42;Ring(dc,rx,cy,11,PALE,4);MoveToEx(dc,rx+8,cy-10,NULL);LineTo(dc,rx+15,cy-10);LineTo(dc,rx+15,cy-3);MoveToEx(dc,rx-8,cy+10,NULL);LineTo(dc,rx-15,cy+10);LineTo(dc,rx-15,cy+3);int dy=sy+sh-37;MoveToEx(dc,rx,dy-11,NULL);LineTo(dc,rx,dy+4);MoveToEx(dc,rx-8,dy-2,NULL);LineTo(dc,rx,dy+6);LineTo(dc,rx+8,dy-2);MoveToEx(dc,rx-11,dy+10,NULL);LineTo(dc,rx+11,dy+10);
 const wchar_t*line1[]={L"Show DNS request",L"Show help",L"Support the"};const wchar_t*line2[]={L"log",L"and tips",L"project"};for(int i=0;i<3;i++){int x=g.margin+i*(g.tileW+g.gap),cx=x+g.tileW/2;Card(dc,x,g.tileCardY,g.tileW,g.tileH);Ring(dc,cx,g.tileCardY,16,PALE,3);if(i==0){MoveToEx(dc,cx-8,g.tileCardY-4,NULL);LineTo(dc,cx+8,g.tileCardY-4);MoveToEx(dc,cx-8,g.tileCardY+2,NULL);LineTo(dc,cx+3,g.tileCardY+2);MoveToEx(dc,cx-8,g.tileCardY+8,NULL);LineTo(dc,cx+1,g.tileCardY+8);}else if(i==1){CenterText(dc,cx-12,g.tileCardY-15,24,L"?",22,PALE,TRUE);}else{CenterText(dc,cx-16,g.tileCardY-14,32,L"♥",24,PALE,TRUE);}int cytext=g.tileCardY+34;CenterText(dc,x,cytext,g.tileW,line1[i],15,MUTED,FALSE);CenterText(dc,x,cytext+20,g.tileW,line2[i],15,MUTED,FALSE);}
 if(g_app.busy||g_app.status[0])CenterText(dc,textX,sy+sh-20,textW,g_app.busy?L"Updating hosts…":g_app.status,13,PALE,FALSE);
 RECT bar={0,g.barY,w,h};HBRUSH bb=CreateSolidBrush(BAR);FillRect(dc,&bar,bb);DeleteObject(bb);int my= g.barY+35;HPEN mp=CreatePen(PS_SOLID,4,PALE);HGDIOBJ old=SelectObject(dc,mp);for(int i=-1;i<=1;i++){MoveToEx(dc,g.margin,my+i*9,NULL);LineTo(dc,g.margin+24,my+i*9);}SelectObject(dc,old);DeleteObject(mp);
  HBRUSH shadow=CreateSolidBrush(RGB(8,8,8)),fab=CreateSolidBrush(RED);HPEN no=CreatePen(PS_NULL,0,RED);ob=SelectObject(dc,shadow);op=SelectObject(dc,no);Ellipse(dc,w/2-38,g.barY-42,w/2+38,g.barY+34);SelectObject(dc,ob);DeleteObject(shadow);ob=SelectObject(dc,fab);op=SelectObject(dc,no);Ellipse(dc,w/2-34,g.barY-50,w/2+34,g.barY+18);SelectObject(dc,ob);SelectObject(dc,op);DeleteObject(fab);DeleteObject(no);CenterText(dc,w/2-25,g.barY-34,50,g_app.protectionOn?L"Ⅱ":L"▶",27,FG,TRUE);
  if(g_app.drawerOpen){RECT dr={0,g.barY-154,w,g.barY};HBRUSH dbr=CreateSolidBrush(BAR);FillRect(dc,&dr,dbr);DeleteObject(dbr);Text(dc,28,g.barY-132,L"GitHub project",18,FG,FALSE);Text(dc,28,g.barY-78,L"Preferences",18,FG,FALSE);}
}
static void HomeClick(HWND hwnd,int x,int y)
{
 RECT r;GetClientRect(hwnd,&r);HomeGeometry g=HomeGeo(r.right,r.bottom);if(y>=g.barY){if(x<90){g_app.drawerOpen=!g_app.drawerOpen;InvalidateRect(hwnd,NULL,TRUE);}else if(x>r.right/2-42&&x<r.right/2+42){if(g_app.protectionOn){if(Hosts_Restore(&g_app.settings)){g_app.protectionOn=FALSE;g_app.blockedCount=g_app.allowedCount=g_app.redirectedCount=0;wcscpy_s(g_app.status,256,L"Protection paused.");}else MessageBoxW(hwnd,L"Could not restore the hosts backup.",APP_TITLE,MB_ICONERROR);}else UI_StartApply(hwnd);InvalidateRect(hwnd,NULL,TRUE);}return;}
 if(g_app.drawerOpen&&y>=g.barY-154){if(y<g.barY-96)ShellExecuteW(hwnd,L"open",L"https://github.com/AdAway/AdAway",NULL,NULL,SW_SHOWNORMAL);else UI_SetPage(hwnd,PAGE_PREFERENCES);g_app.drawerOpen=FALSE;return;}
 if(y>=g.statY&&y<=g.statY+g.statH+18){UI_SetPage(hwnd,PAGE_RULES);return;}if(y>=g.sourceY&&y<=g.sourceY+g.sourceH){if(x>r.right-72)UI_StartApply(hwnd);else UI_SetPage(hwnd,PAGE_SOURCES);return;}
 if(y>=g.tileCardY-22&&y<=g.tileCardY+g.tileH+16){if(x<g.margin+g.tileW){MessageBoxW(hwnd,L"Windows hosts-file mode does not collect DNS request logs.",APP_TITLE,MB_ICONINFORMATION);}else if(x<g.margin+2*(g.tileW+g.gap)){ShellExecuteW(hwnd,L"open",L"https://github.com/AdAway/AdAway/wiki",NULL,NULL,SW_SHOWNORMAL);}else ShellExecuteW(hwnd,L"open",L"https://adaway.org/#support",NULL,NULL,SW_SHOWNORMAL);}
}
static void SaveEdits(void){if(g_app.page==PAGE_SOURCES&&g_app.selectedSource>=0&&g_app.selectedSource<g_app.settings.sourceCount){HostSource*s=&g_app.settings.sources[g_app.selectedSource];GetWindowTextW(g_app.sourceNameEdit,s->name,MAX_SOURCE_NAME);GetWindowTextW(g_app.sourceUrlEdit,s->url,MAX_SOURCE_URL);}if(g_app.page==PAGE_RULES){GetWindowTextW(g_app.allowEdit,g_app.settings.allowedText,MAX_RULE_TEXT);GetWindowTextW(g_app.blockEdit,g_app.settings.blockedText,MAX_RULE_TEXT);Settings_SaveRuleFiles(&g_app.settings);}Settings_Save(&g_app.settings);}
LRESULT CALLBACK MainWndProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp)
{
 switch(msg){case WM_CREATE:g_app.font=GetStockObject(DEFAULT_GUI_FONT);g_app.page=PAGE_HOME;g_app.selectedSource=-1;Layout(hwnd);return 0;
 case WM_GETMINMAXINFO:{MINMAXINFO*mi=(MINMAXINFO*)lp;mi->ptMinTrackSize.x=720;mi->ptMinTrackSize.y=560;return 0;}
 case WM_ERASEBKGND:return 1;
 case WM_SIZE:if(g_app.page==PAGE_RULES||g_app.page==PAGE_SOURCES)SaveEdits();Layout(hwnd);InvalidateRect(hwnd,NULL,TRUE);return 0;
 case WM_PAINT:{PAINTSTRUCT ps;HDC dc=BeginPaint(hwnd,&ps);RECT r;GetClientRect(hwnd,&r);if(g_app.page==PAGE_HOME){DrawHome(dc,hwnd,r.right,r.bottom);}else{HBRUSH b=CreateSolidBrush(BG);FillRect(dc,&r,b);DeleteObject(b);Text(dc,24,22,L"‹  AdAway",20,FG,TRUE);if(g_app.page==PAGE_SOURCES){Text(dc,24,68,L"Hosts sources",22,FG,TRUE);Text(dc,24,102,L"Select sources to include, then return to Overview and apply.",14,MUTED,FALSE);}else if(g_app.page==PAGE_RULES){Text(dc,24,68,L"Your lists",22,FG,TRUE);}else{Text(dc,24,68,L"Preferences",22,FG,TRUE);Card(dc,24,112,r.right-48,108);Text(dc,44,130,L"Hosts installation",18,FG,TRUE);Text(dc,44,164,L"Windows hosts file",15,MUTED,FALSE);Text(dc,44,188,L"Restore the saved original file",15,MUTED,FALSE);}}EndPaint(hwnd,&ps);return 0;}
 case WM_LBUTTONUP:if(g_app.page==PAGE_HOME){HomeClick(hwnd,GET_X_LPARAM(lp),GET_Y_LPARAM(lp));return 0;}if(GET_Y_LPARAM(lp)<52){UI_SetPage(hwnd,PAGE_HOME);return 0;}break;
 case WM_COMMAND:{int id=LOWORD(wp);if(id==ID_HOME){SaveEdits();UI_SetPage(hwnd,PAGE_HOME);return 0;}if(id==ID_SOURCES){SaveEdits();UI_SetPage(hwnd,PAGE_SOURCES);return 0;}if(id==ID_RULES){SaveEdits();UI_SetPage(hwnd,PAGE_RULES);return 0;}if(id==ID_APPLY){SaveEdits();UI_StartApply(hwnd);return 0;}if(id==ID_RESTORE){if(Hosts_Restore(&g_app.settings)){g_app.protectionOn=FALSE;g_app.blockedCount=g_app.allowedCount=g_app.redirectedCount=0;wcscpy_s(g_app.status,256,L"Original hosts file restored.");}else MessageBoxW(hwnd,L"Could not restore the backup hosts file.",APP_TITLE,MB_ICONERROR);InvalidateRect(hwnd,NULL,TRUE);return 0;}if(id==ID_SAVE){SaveEdits();UI_SetPage(hwnd,g_app.page);return 0;}if(id==ID_ADD){SaveEdits();if(g_app.settings.sourceCount<MAX_SOURCES){int i=g_app.settings.sourceCount++;HostSource*s=&g_app.settings.sources[i];wcscpy_s(s->name,MAX_SOURCE_NAME,L"New hosts source");wcscpy_s(s->url,MAX_SOURCE_URL,L"https://");s->enabled=TRUE;g_app.selectedSource=i;Settings_Save(&g_app.settings);Layout(hwnd);}return 0;}if(id==ID_TOGGLE_SOURCE&&g_app.selectedSource>=0&&g_app.selectedSource<g_app.settings.sourceCount){SaveEdits();g_app.settings.sources[g_app.selectedSource].enabled=!g_app.settings.sources[g_app.selectedSource].enabled;Settings_Save(&g_app.settings);UI_SetPage(hwnd,PAGE_SOURCES);return 0;}if(id==1&&HIWORD(wp)==LBN_SELCHANGE){SaveEdits();g_app.selectedSource=(int)SendMessageW(g_app.sourceList,LB_GETCURSEL,0,0);if(g_app.selectedSource>=0){HostSource*s=&g_app.settings.sources[g_app.selectedSource];SetWindowTextW(g_app.sourceNameEdit,s->name);SetWindowTextW(g_app.sourceUrlEdit,s->url);}return 0;}break;}
 case WM_APP_DONE:{WorkerData*d=(WorkerData*)lp;g_app.busy=FALSE;if(d->result.success){g_app.blockedCount=d->result.blockedCount;g_app.allowedCount=d->result.allowedCount;g_app.redirectedCount=d->result.redirectedCount;g_app.updatedSources=d->result.updatedSources;g_app.protectionOn=TRUE;wcscpy_s(g_app.status,256,L"Protection updated successfully.");}else{wcsncpy_s(g_app.status,256,d->result.message,_TRUNCATE);MessageBoxW(hwnd,d->result.message,APP_TITLE,MB_ICONWARNING);}RuleSet_Free(&d->blocked);RuleSet_Free(&d->allowed);RuleSet_Free(&d->redirected);free(d);InvalidateRect(hwnd,NULL,TRUE);return 0;}
 case WM_DESTROY:Settings_Save(&g_app.settings);PostQuitMessage(0);return 0;}
 return DefWindowProcW(hwnd,msg,wp,lp);
}
