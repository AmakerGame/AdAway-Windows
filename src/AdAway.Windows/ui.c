#include "app.h"
#include <commctrl.h>
#include <shellapi.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define ID_HOME 1001
#define ID_SOURCES 1002
#define ID_RULES 1003
#define ID_APPLY 1004
#define ID_RESTORE 1005
#define ID_ADD 1006
#define ID_SAVE 1007
#define ID_TOGGLE_SOURCE 1008
#define WM_APP_DONE (WM_APP + 1)
static const COLORREF BG=RGB(18,18,18), CARD=RGB(45,45,45), RED=RGB(183,28,28), FG=RGB(245,245,245), MUTED=RGB(185,185,185);
static HWND Add(HWND parent, const wchar_t *klass, const wchar_t *text, DWORD style, int id)
{ return CreateWindowExW(0, klass, text, WS_CHILD|WS_VISIBLE|style, 0,0,10,10,parent,(HMENU)(INT_PTR)id,GetModuleHandleW(NULL),NULL); }
static void Place(HWND h,int x,int y,int w,int height){if(h)MoveWindow(h,x,y,w,height,TRUE);}
static void SaveEdits(void);
static void Text(HDC dc,int x,int y,const wchar_t *s,int size,COLORREF color,BOOL bold)
{ HFONT f=CreateFontW(-size,0,0,0,bold?FW_BOLD:FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI"); HFONT old=SelectObject(dc,f); SetBkMode(dc,TRANSPARENT); SetTextColor(dc,color); TextOutW(dc,x,y,s,(int)wcslen(s)); SelectObject(dc,old); DeleteObject(f); }
static void LabelNow(HWND hwnd,int x,int y,const wchar_t *s){HDC dc=GetDC(hwnd);Text(dc,x,y,s,15,MUTED,FALSE);ReleaseDC(hwnd,dc);}
static void Card(HDC dc,int x,int y,int w,int h){HBRUSH b=CreateSolidBrush(CARD); RECT r={x,y,x+w,y+h}; FillRect(dc,&r,b); DeleteObject(b);}
static void ClearControls(HWND hwnd){HWND c=GetWindow(hwnd,GW_CHILD);while(c){HWND next=GetWindow(c,GW_HWNDNEXT);DestroyWindow(c);c=next;}g_app.sourceList=g_app.sourceNameEdit=g_app.sourceUrlEdit=g_app.allowEdit=g_app.blockEdit=NULL;}
static void Layout(HWND hwnd)
{
 RECT r;GetClientRect(hwnd,&r);int w=r.right,h=r.bottom,p=24; ClearControls(hwnd);
 if(g_app.page==PAGE_HOME){
  HWND a=Add(hwnd,L"BUTTON",L"Hosts Sources",BS_PUSHBUTTON,ID_SOURCES); Place(a,p,390,w/2-p,44);
  HWND b=Add(hwnd,L"BUTTON",L"Allow / Block lists",BS_PUSHBUTTON,ID_RULES); Place(b,w/2+4,390,w/2-p-4,44);
  HWND c=Add(hwnd,L"BUTTON",L"Apply protection",BS_PUSHBUTTON,ID_APPLY); Place(c,p,h-102,w-2*p,46);
  HWND d=Add(hwnd,L"BUTTON",L"Restore original hosts file",BS_PUSHBUTTON,ID_RESTORE); Place(d,p,h-54,w-2*p,38);
 } else if(g_app.page==PAGE_SOURCES){
  HWND back=Add(hwnd,L"BUTTON",L"‹  Overview",BS_PUSHBUTTON,ID_HOME);Place(back,p,12,130,34);
  g_app.sourceList=Add(hwnd,L"LISTBOX",L"",LBS_NOTIFY|WS_VSCROLL|WS_BORDER,1);Place(g_app.sourceList,p,58,w-2*p,230);
  for(int i=0;i<g_app.settings.sourceCount;i++){wchar_t row[300];_snwprintf_s(row,300,_TRUNCATE,L"%s%s  —  %s",g_app.settings.sources[i].enabled?L"☑  ":L"☐  ",g_app.settings.sources[i].name,g_app.settings.sources[i].url);SendMessageW(g_app.sourceList,LB_ADDSTRING,0,(LPARAM)row);}
  LabelNow(hwnd,p,300,L"Select a source, then edit its details");
  g_app.sourceNameEdit=Add(hwnd,L"EDIT",L"",ES_AUTOHSCROLL|WS_BORDER,2);Place(g_app.sourceNameEdit,p,330,w-2*p,32);
  g_app.sourceUrlEdit=Add(hwnd,L"EDIT",L"",ES_AUTOHSCROLL|WS_BORDER,3);Place(g_app.sourceUrlEdit,p,372,w-2*p,32);
  HWND add=Add(hwnd,L"BUTTON",L"Add source",BS_PUSHBUTTON,ID_ADD);Place(add,p,416,150,38);
  HWND save=Add(hwnd,L"BUTTON",L"Save source",BS_PUSHBUTTON,ID_SAVE);Place(save,p+160,416,150,38);
  HWND toggle=Add(hwnd,L"BUTTON",L"Enable / disable",BS_PUSHBUTTON,ID_TOGGLE_SOURCE);Place(toggle,p+320,416,160,38);
 } else {
  HWND back=Add(hwnd,L"BUTTON",L"‹  Overview",BS_PUSHBUTTON,ID_HOME);Place(back,p,12,130,34);
  {HDC dc=GetDC(hwnd);Text(dc,p,62,L"Allowed domains (one per line)",16,FG,TRUE);ReleaseDC(hwnd,dc);}
  g_app.allowEdit=Add(hwnd,L"EDIT",g_app.settings.allowedText,ES_MULTILINE|ES_AUTOVSCROLL|WS_VSCROLL|WS_BORDER,4);Place(g_app.allowEdit,p,88,w-2*p,(h-170)/2);
  {HDC dc=GetDC(hwnd);Text(dc,p,100+(h-170)/2,L"Blocked domains (one per line)",16,FG,TRUE);ReleaseDC(hwnd,dc);}
  g_app.blockEdit=Add(hwnd,L"EDIT",g_app.settings.blockedText,ES_MULTILINE|ES_AUTOVSCROLL|WS_VSCROLL|WS_BORDER,5);Place(g_app.blockEdit,p,126+(h-170)/2,w-2*p,(h-170)/2);
  HWND save=Add(hwnd,L"BUTTON",L"Save lists",BS_PUSHBUTTON,ID_SAVE);Place(save,p,h-48,w-2*p,38);
 }
}
void UI_Refresh(HWND hwnd){InvalidateRect(hwnd,NULL,TRUE);}
void UI_SetPage(HWND hwnd,AppPage page){g_app.page=page;Layout(hwnd);InvalidateRect(hwnd,NULL,TRUE);}
void UI_UpdateControls(HWND hwnd){(void)hwnd;}
typedef struct WorkerData {ApplyResult result;RuleSet blocked,allowed,redirected;} WorkerData;
static DWORD WINAPI ApplyWorker(void *arg){WorkerData *d=(WorkerData*)arg;RuleSet_Init(&d->blocked);RuleSet_Init(&d->allowed);RuleSet_Init(&d->redirected);if(Blocklist_Build(&g_app.settings,&d->blocked,&d->allowed,&d->redirected,&d->result)){if(!Hosts_Apply(&g_app.settings,&d->blocked,&d->allowed,&d->redirected)){d->result.success=FALSE;wcscpy_s(d->result.message,512,L"Could not update the Windows hosts file. Run AdAway as administrator.");}else d->result.success=TRUE;}PostMessageW(g_app.window,WM_APP_DONE,0,(LPARAM)d);return 0;}
void UI_StartApply(HWND hwnd){if(g_app.busy)return;g_app.busy=TRUE;wcscpy_s(g_app.status,256,L"Updating host sources…");InvalidateRect(hwnd,NULL,TRUE);WorkerData*d=calloc(1,sizeof(*d));if(!d){g_app.busy=FALSE;return;}HANDLE t=CreateThread(NULL,0,ApplyWorker,d,0,NULL);if(t)CloseHandle(t);else{free(d);g_app.busy=FALSE;}}
static void SaveEdits(void){if(g_app.page==PAGE_SOURCES&&g_app.selectedSource>=0&&g_app.selectedSource<g_app.settings.sourceCount){HostSource*s=&g_app.settings.sources[g_app.selectedSource];GetWindowTextW(g_app.sourceNameEdit,s->name,MAX_SOURCE_NAME);GetWindowTextW(g_app.sourceUrlEdit,s->url,MAX_SOURCE_URL);}if(g_app.page==PAGE_RULES){GetWindowTextW(g_app.allowEdit,g_app.settings.allowedText,MAX_RULE_TEXT);GetWindowTextW(g_app.blockEdit,g_app.settings.blockedText,MAX_RULE_TEXT);Settings_SaveRuleFiles(&g_app.settings);}Settings_Save(&g_app.settings);}
LRESULT CALLBACK MainWndProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp)
{
 switch(msg){case WM_CREATE:g_app.font=GetStockObject(DEFAULT_GUI_FONT);g_app.page=PAGE_HOME;g_app.selectedSource=-1;Layout(hwnd);return 0;
 case WM_SIZE:if(g_app.page==PAGE_RULES||g_app.page==PAGE_SOURCES)SaveEdits();Layout(hwnd);return 0;
 case WM_PAINT:{PAINTSTRUCT ps;HDC dc=BeginPaint(hwnd,&ps);RECT r;GetClientRect(hwnd,&r);HBRUSH b=CreateSolidBrush(BG);FillRect(dc,&r,b);DeleteObject(b);if(g_app.page==PAGE_HOME){Card(dc,20,18,r.right-40,86);if(g_app.logo)DrawIconEx(dc,34,35,g_app.logo,48,48,0,NULL,DI_NORMAL);Text(dc,94,34,L"AdAway",26,FG,TRUE);Text(dc,96,68,L"Ad blocker",14,MUTED,FALSE);
  int gap=10,cw=(r.right-48-gap*2)/3,y=122;const wchar_t*labels[]={L"Blocked",L"Allowed",L"Redirected"};size_t nums[]={g_app.blockedCount,g_app.allowedCount,g_app.redirectedCount};for(int i=0;i<3;i++){Card(dc,24+i*(cw+gap),y,cw,108);wchar_t n[32];_snwprintf_s(n,32,_TRUNCATE,L"%zu",nums[i]);Text(dc,40+i*(cw+gap),y+18,n,26,FG,TRUE);Text(dc,40+i*(cw+gap),y+62,labels[i],14,MUTED,FALSE);}
  Card(dc,24,246,r.right-48,112);Text(dc,42,263,L"Hosts source",17,FG,TRUE);Text(dc,42,294,L"Updated sources",14,MUTED,FALSE);Text(dc,42,320,g_app.busy?L"Downloading and applying…":L"Ready",15,FG,FALSE);
  Card(dc,24,372,r.right-48,70);Text(dc,42,393,L"Help      GitHub      Support",15,MUTED,FALSE);if(g_app.status[0])Text(dc,24,r.bottom-132,g_app.status,13,MUTED,FALSE);
 }else{Text(dc,24,55,g_app.page==PAGE_SOURCES?L"Hosts Sources":L"Allow / Block lists",22,FG,TRUE);}EndPaint(hwnd,&ps);return 0;}
 case WM_COMMAND:{int id=LOWORD(wp);if(id==ID_HOME){SaveEdits();UI_SetPage(hwnd,PAGE_HOME);return 0;}if(id==ID_SOURCES){SaveEdits();UI_SetPage(hwnd,PAGE_SOURCES);return 0;}if(id==ID_RULES){SaveEdits();UI_SetPage(hwnd,PAGE_RULES);return 0;}if(id==ID_APPLY){SaveEdits();UI_StartApply(hwnd);return 0;}if(id==ID_RESTORE){if(Hosts_Restore(&g_app.settings)){g_app.protectionOn=FALSE;g_app.blockedCount=g_app.allowedCount=g_app.redirectedCount=0;wcscpy_s(g_app.status,256,L"Original hosts file restored.");}else MessageBoxW(hwnd,L"Could not restore the backup hosts file.",APP_TITLE,MB_ICONERROR);InvalidateRect(hwnd,NULL,TRUE);return 0;}if(id==ID_SAVE){SaveEdits();UI_SetPage(hwnd,g_app.page);return 0;}if(id==ID_ADD){SaveEdits();if(g_app.settings.sourceCount<MAX_SOURCES){int i=g_app.settings.sourceCount++;HostSource*s=&g_app.settings.sources[i];wcscpy_s(s->name,MAX_SOURCE_NAME,L"New hosts source");wcscpy_s(s->url,MAX_SOURCE_URL,L"https://");s->enabled=TRUE;g_app.selectedSource=i;Settings_Save(&g_app.settings);Layout(hwnd);}return 0;}if(id==ID_TOGGLE_SOURCE&&g_app.selectedSource>=0&&g_app.selectedSource<g_app.settings.sourceCount){SaveEdits();g_app.settings.sources[g_app.selectedSource].enabled=!g_app.settings.sources[g_app.selectedSource].enabled;Settings_Save(&g_app.settings);UI_SetPage(hwnd,PAGE_SOURCES);return 0;}if(id==1&&HIWORD(wp)==LBN_SELCHANGE){SaveEdits();g_app.selectedSource=(int)SendMessageW(g_app.sourceList,LB_GETCURSEL,0,0);if(g_app.selectedSource>=0){HostSource*s=&g_app.settings.sources[g_app.selectedSource];SetWindowTextW(g_app.sourceNameEdit,s->name);SetWindowTextW(g_app.sourceUrlEdit,s->url);}return 0;}break;}
 case WM_APP_DONE:{WorkerData*d=(WorkerData*)lp;g_app.busy=FALSE;if(d->result.success){g_app.blockedCount=d->result.blockedCount;g_app.allowedCount=d->result.allowedCount;g_app.redirectedCount=d->result.redirectedCount;g_app.protectionOn=TRUE;wcscpy_s(g_app.status,256,L"Protection updated successfully.");}else{wcsncpy_s(g_app.status,256,d->result.message,_TRUNCATE);MessageBoxW(hwnd,d->result.message,APP_TITLE,MB_ICONWARNING);}RuleSet_Free(&d->blocked);RuleSet_Free(&d->allowed);RuleSet_Free(&d->redirected);free(d);InvalidateRect(hwnd,NULL,TRUE);return 0;}
 case WM_DESTROY:Settings_Save(&g_app.settings);PostQuitMessage(0);return 0;}
 return DefWindowProcW(hwnd,msg,wp,lp);
}
