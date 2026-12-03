#include "app.h"
#include <commctrl.h>
#include <shellapi.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <windowsx.h>
#include <ws2tcpip.h>
#include <shlwapi.h>
#include <commdlg.h>

#define WM_APP_DONE (WM_APP + 1)
#define WM_APP_PROGRESS (WM_APP + 3)
#define SOURCE_PAGE_SIZE 100
static COLORREF BG=RGB(17,17,17), CARD=RGB(66,66,66), BAR=RGB(43,43,43), FG=RGB(245,245,245), MUTED=RGB(204,204,204), PALE=RGB(218,218,218);
static COLORREF EDITBG=RGB(36,36,36), CARD2=RGB(49,49,49), SHADOW=RGB(8,8,8), BTN_OFF=RGB(48,48,48), BTN_HOT=RGB(82,82,82);
static const COLORREF RED=RGB(183,28,28), HDR=RGB(255,255,255), HDR2=RGB(232,232,232);
static BOOL g_lightTheme=FALSE;
static HICON g_darkIcons[HOME_ICON_COUNT];

static BOOL SystemUsesLightTheme(void)
{
 DWORD value=0,size=sizeof(value);
 if(RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"AppsUseLightTheme",RRF_RT_REG_DWORD,NULL,&value,&size)==ERROR_SUCCESS)return value!=0;
 return FALSE;
}
/* Same three modes as the dark theme preference of the Android app. */
static void ApplyTheme(HWND hwnd)
{
 int mode=g_app.settings.themeMode;
 g_lightTheme=mode==1||(mode==0&&SystemUsesLightTheme());
 if(g_lightTheme){
  BG=RGB(238,238,238);CARD=RGB(255,255,255);BAR=RGB(224,224,224);FG=RGB(33,33,33);MUTED=RGB(97,97,97);PALE=RGB(66,66,66);
  EDITBG=RGB(255,255,255);CARD2=RGB(245,245,245);SHADOW=RGB(200,200,200);BTN_OFF=RGB(214,214,214);BTN_HOT=RGB(224,224,224);
 }else{
  BG=RGB(17,17,17);CARD=RGB(66,66,66);BAR=RGB(43,43,43);FG=RGB(245,245,245);MUTED=RGB(204,204,204);PALE=RGB(218,218,218);
  EDITBG=RGB(36,36,36);CARD2=RGB(49,49,49);SHADOW=RGB(8,8,8);BTN_OFF=RGB(48,48,48);BTN_HOT=RGB(82,82,82);
 }
 if(g_app.editBrush)DeleteObject(g_app.editBrush);
 g_app.editBrush=CreateSolidBrush(EDITBG);
 if(hwnd){
  HMODULE dwm=LoadLibraryW(L"dwmapi.dll");
  if(dwm){
   typedef HRESULT (WINAPI *SetAttr)(HWND,DWORD,LPCVOID,DWORD);
   SetAttr set=(SetAttr)(void*)GetProcAddress(dwm,"DwmSetWindowAttribute");
   BOOL dark=!g_lightTheme;
   if(set)set(hwnd,20,&dark,sizeof(dark));
   FreeLibrary(dwm);
  }
 }
}
/* The bundled icons are white; tint them dark on the light theme, keeping the alpha channel. */
static HICON TintIcon(HICON src,COLORREF color)
{
 ICONINFO info;HICON out=NULL;BITMAP bm;
 if(!src||!GetIconInfo(src,&info))return NULL;
 if(info.hbmColor&&GetObjectW(info.hbmColor,sizeof(bm),&bm)&&bm.bmWidth>0&&bm.bmHeight>0){
  BITMAPINFO bi;ZeroMemory(&bi,sizeof(bi));
  bi.bmiHeader.biSize=sizeof(bi.bmiHeader);bi.bmiHeader.biWidth=bm.bmWidth;bi.bmiHeader.biHeight=-bm.bmHeight;
  bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
  size_t count=(size_t)bm.bmWidth*(size_t)bm.bmHeight;DWORD *pixels=(DWORD*)malloc(count*sizeof(DWORD));HDC dc=GetDC(NULL);
  if(pixels&&dc&&GetDIBits(dc,info.hbmColor,0,(UINT)bm.bmHeight,pixels,&bi,DIB_RGB_COLORS)==bm.bmHeight){
   DWORD rgb=((DWORD)GetRValue(color)<<16)|((DWORD)GetGValue(color)<<8)|(DWORD)GetBValue(color);BOOL hasAlpha=FALSE;
   for(size_t i=0;i<count;i++)if(pixels[i]>>24){hasAlpha=TRUE;break;}
   if(hasAlpha){
    for(size_t i=0;i<count;i++)pixels[i]=(pixels[i]&0xFF000000u)|rgb;
    if(SetDIBits(dc,info.hbmColor,0,(UINT)bm.bmHeight,pixels,&bi,DIB_RGB_COLORS))out=CreateIconIndirect(&info);
   }
  }
  if(dc)ReleaseDC(NULL,dc);
  free(pixels);
 }
 if(info.hbmColor)DeleteObject(info.hbmColor);
 if(info.hbmMask)DeleteObject(info.hbmMask);
 return out;
}
static HICON ThemeIcon(int index)
{
 HICON original=g_app.homeIcons[index];
 if(!g_lightTheme||index==HOME_ICON_PAUSE||!original)return original;
 if(!g_darkIcons[index])g_darkIcons[index]=TintIcon(original,RGB(66,66,66));
 return g_darkIcons[index]?g_darkIcons[index]:original;
}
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
static int g_ruleLineStart[MAX_VISIBLE_RULES];
static int g_ruleLineEnd[MAX_VISIBLE_RULES];
static int g_ruleVisibleMap[MAX_VISIBLE_RULES];
static BOOL g_ruleVisibleFromSource[MAX_VISIBLE_RULES];
static int g_ruleVisibleSourceMap[MAX_VISIBLE_RULES];
static wchar_t g_sourceVisibleLines[SOURCE_PAGE_SIZE][512];
static int g_sourceVisibleCount;
static int g_ruleLineCount;
static int g_ruleVisibleCount;
static void TrimRule(wchar_t *text);

static wchar_t *CurrentRuleText(void)
{
 if(g_app.selectedRuleType==1)return g_app.settings.allowedText;
 if(g_app.selectedRuleType==2)return g_app.settings.redirectedText;
 return g_app.settings.blockedText;
}
static const wchar_t *CurrentSourceRulePath(void)
{
 if(g_app.selectedRuleType==1)return g_app.settings.sourceAllowedPath;
 if(g_app.selectedRuleType==2)return g_app.settings.sourceRedirectedPath;
 return g_app.settings.sourceBlockedPath;
}
static wchar_t *CurrentDisabledSourceText(void)
{
 if(g_app.selectedRuleType==1)return g_app.settings.sourceDisabledAllowedText;
 if(g_app.selectedRuleType==2)return g_app.settings.sourceDisabledRedirectedText;
 return g_app.settings.sourceDisabledBlockedText;
}
static BOOL IsSourceRuleDisabled(const wchar_t *rule)
{
 wchar_t *text=CurrentDisabledSourceText();size_t length=wcsnlen_s(text,MAX_RULE_TEXT);int begin=0;
 while((size_t)begin<length){
  int end=begin;while((size_t)end<length&&text[end]!=L'\n')end++;
  wchar_t line[512];size_t count=(size_t)(end-begin);if(count>=_countof(line))count=_countof(line)-1;
  memcpy(line,text+begin,count*sizeof(wchar_t));line[count]=L'\0';TrimRule(line);
  if(line[0]&&wcscmp(line,rule)==0)return TRUE;
  begin=end+1;
 }
 return FALSE;
}
static const wchar_t *SourceTypeName(const HostSource *source)
{
 return source->allowList?L"Allow":L"Block";
}
static const wchar_t *SourceLocationName(const HostSource *source)
{
 return source->localFile?L"Location: File":L"Location: URL";
}
static void ApproximateDelay(ULONGLONG from,wchar_t *out,size_t cch)
{
 ULONGLONG now=Blocklist_UnixNow(),minutes=now>from?(now-from)/60:0;
 if(minutes<60){wcsncpy_s(out,cch,L"few minutes",_TRUNCATE);return;}
 ULONGLONG hours=minutes/60;
 if(hours<24){_snwprintf_s(out,cch,_TRUNCATE,L"%llu hour%s",hours,hours==1?L"":L"s");return;}
 ULONGLONG days=hours/24;
 if(days<30){_snwprintf_s(out,cch,_TRUNCATE,L"%llu day%s",days,days==1?L"":L"s");return;}
 ULONGLONG months=days/30;
 _snwprintf_s(out,cch,_TRUNCATE,L"%llu month%s",months,months==1?L"":L"s");
}
static void SourceStatusText(const HostSource *source,wchar_t *out,size_t cch)
{
 wchar_t delay[48];
 if(!source->enabled){wcsncpy_s(out,cch,L"Disabled",_TRUNCATE);return;}
 if(source->onlineModified){
  ApproximateDelay(source->onlineModified,delay,_countof(delay));
  if(!source->localModified)_snwprintf_s(out,cch,_TRUNCATE,L"Last update %s ago",delay);
  else if(source->onlineModified>source->localModified)_snwprintf_s(out,cch,_TRUNCATE,L"Need update for %s",delay);
  else _snwprintf_s(out,cch,_TRUNCATE,L"Up-to-date for %s",delay);
 }else if(source->localModified){
  ApproximateDelay(source->localModified,delay,_countof(delay));
  _snwprintf_s(out,cch,_TRUNCATE,L"Installed %s ago",delay);
 }else wcsncpy_s(out,cch,L"Unknown update status",_TRUNCATE);
}
static void SourceHostCount(const HostSource *source,wchar_t *out,size_t cch)
{
 out[0]=L'\0';
 if(!source->enabled||!source->ruleCount)return;
 if(source->ruleCount<1000)_snwprintf_s(out,cch,_TRUNCATE,L"%llu hosts",source->ruleCount);
 else if(source->ruleCount<1000000)_snwprintf_s(out,cch,_TRUNCATE,L"%.1fk hosts",source->ruleCount/1000.0);
 else _snwprintf_s(out,cch,_TRUNCATE,L"%.1fM hosts",source->ruleCount/1000000.0);
}
static const wchar_t *DisabledRulePrefix(void){return L"# AdAway-disabled: ";}
static void TrimRule(wchar_t *text)
{
 size_t n=wcslen(text);while(n&&(text[n-1]==L' '||text[n-1]==L'\t'||text[n-1]==L'\r'))text[--n]=L'\0';
 size_t i=0;while(text[i]==L' '||text[i]==L'\t')i++;if(i)memmove(text,text+i,(wcslen(text+i)+1)*sizeof(wchar_t));
}
static BOOL RuleDomainValid(const wchar_t *value,BOOL wildcard)
{
 wchar_t text[DOMAIN_CAP];wcsncpy_s(text,DOMAIN_CAP,value,_TRUNCATE);TrimRule(text);
 if(wildcard&&text[0]==L'*'&&text[1]==L'.')memmove(text,text+2,(wcslen(text+2)+1)*sizeof(wchar_t));
 size_t n=wcslen(text);while(n&&text[n-1]==L'.')text[--n]=L'\0';
 if(!n||n>253||!wcschr(text,L'.')||_wcsicmp(text,L"localhost")==0)return FALSE;
 size_t label=0;
 for(size_t i=0;i<n;i++){
  wchar_t c=text[i];
  if(c==L'.'){if(!label||label>63||text[i-1]==L'-')return FALSE;label=0;continue;}
  if(!((c>=L'a'&&c<=L'z')||(c>=L'A'&&c<=L'Z')||(c>=L'0'&&c<=L'9')||c==L'-'))return FALSE;
  if(!label&&c==L'-')return FALSE;label++;
 }
 return label>0&&label<=63&&text[n-1]!=L'-';
}
static BOOL RuleIpValid(const wchar_t *value)
{
 IN_ADDR v4;IN6_ADDR v6;
 return InetPtonW(AF_INET,value,&v4)==1||InetPtonW(AF_INET6,value,&v6)==1;
}
static void ClearControls(HWND hwnd){HWND c=GetWindow(hwnd,GW_CHILD);while(c){HWND next=GetWindow(c,GW_HWNDNEXT);DestroyWindow(c);c=next;}g_app.sourceList=g_app.sourceNameEdit=g_app.sourceUrlEdit=g_app.allowEdit=g_app.blockEdit=NULL;g_app.ruleList=g_app.ruleSearch=g_app.ruleDomainEdit=g_app.ruleTargetEdit=g_app.pageText=NULL;g_app.prefRedirect4=g_app.prefRedirect6=NULL;}
static void RebuildRuleList(HWND hwnd)
{
 (void)hwnd;
 if(!IsWindow(g_app.ruleList))return;
 SendMessageW(g_app.ruleList,LB_RESETCONTENT,0,0);g_ruleLineCount=0;g_ruleVisibleCount=0;g_app.selectedSourceRule=FALSE;
 g_sourceVisibleCount=0;
 wchar_t *text=CurrentRuleText();size_t length=wcsnlen_s(text,MAX_RULE_TEXT);int begin=0;
 wchar_t query[256]=L"";if(IsWindow(g_app.ruleSearch))GetWindowTextW(g_app.ruleSearch,query,256);TrimRule(query);
 if(g_app.includeSourceRules&&g_app.sourceRulesAvailable){
  FILE *sourceFile=NULL;
  if(_wfopen_s(&sourceFile,CurrentSourceRulePath(),L"rb")==0&&sourceFile){
   char raw[2048];size_t matched=0;size_t pageStart=(size_t)g_app.sourceRulePage*SOURCE_PAGE_SIZE;
   while(fgets(raw,sizeof(raw),sourceFile)){
    size_t rawLength=strlen(raw);while(rawLength&&(raw[rawLength-1]=='\r'||raw[rawLength-1]=='\n'))raw[--rawLength]='\0';
    if(!rawLength)continue;
    wchar_t line[512];int chars=MultiByteToWideChar(CP_UTF8,0,raw,(int)rawLength,line,(int)_countof(line)-1);
    if(chars<=0)continue;line[chars]=L'\0';TrimRule(line);
    if(query[0]&&!StrStrIW(line,query))continue;
    if(matched>=pageStart&&g_sourceVisibleCount<SOURCE_PAGE_SIZE&&g_ruleVisibleCount<MAX_VISIBLE_RULES){
     int sourceIndex=g_sourceVisibleCount++;
     wcsncpy_s(g_sourceVisibleLines[sourceIndex],_countof(g_sourceVisibleLines[sourceIndex]),line,_TRUNCATE);
     wchar_t row[560];_snwprintf_s(row,_countof(row),_TRUNCATE,IsSourceRuleDisabled(line)?L"○ [source disabled]  %s":L"● [source]  %s",line);
     int visible=(int)SendMessageW(g_app.ruleList,LB_ADDSTRING,0,(LPARAM)row);
     if(visible!=LB_ERR&&visible!=LB_ERRSPACE){g_ruleVisibleFromSource[g_ruleVisibleCount]=TRUE;g_ruleVisibleSourceMap[g_ruleVisibleCount]=sourceIndex;g_ruleVisibleMap[g_ruleVisibleCount++]=-1;}
    }
    matched++;
   }
   fclose(sourceFile);
   g_app.sourceRulePageCount=(int)((matched+SOURCE_PAGE_SIZE-1)/SOURCE_PAGE_SIZE);
   if(!g_app.sourceRulePageCount)g_app.sourceRulePageCount=1;
   if(g_app.sourceRulePage>=g_app.sourceRulePageCount){g_app.sourceRulePage=g_app.sourceRulePageCount-1;RebuildRuleList(hwnd);return;}
  }
 }else g_app.sourceRulePageCount=1;
 while((size_t)begin<length&&g_ruleLineCount<MAX_VISIBLE_RULES&&g_ruleVisibleCount<MAX_VISIBLE_RULES){
  int end=begin;while((size_t)end<length&&text[end]!=L'\n')end++;
  g_ruleLineStart[g_ruleLineCount]=begin;g_ruleLineEnd[g_ruleLineCount]=end;
  wchar_t line[512];size_t copy=(size_t)(end-begin);if(copy>=_countof(line))copy=_countof(line)-1;
  memcpy(line,text+begin,copy*sizeof(wchar_t));line[copy]=L'\0';TrimRule(line);
  BOOL disabled=_wcsnicmp(line,DisabledRulePrefix(),wcslen(DisabledRulePrefix()))==0;
  if(disabled)memmove(line,line+wcslen(DisabledRulePrefix()),(wcslen(line+wcslen(DisabledRulePrefix())+1))*sizeof(wchar_t));
  if(line[0]&&line[0]!=L'#'&&(!query[0]||StrStrIW(line,query))){
   wchar_t row[560];_snwprintf_s(row,_countof(row),_TRUNCATE,L"%s%s",disabled?L"○  ":L"●  ",line);
   int visible=(int)SendMessageW(g_app.ruleList,LB_ADDSTRING,0,(LPARAM)row);
   if(visible!=LB_ERR&&visible!=LB_ERRSPACE){g_ruleVisibleFromSource[g_ruleVisibleCount]=FALSE;g_ruleVisibleMap[g_ruleVisibleCount++]=g_ruleLineCount;}
  }
  g_ruleLineCount++;begin=end+1;
 }
}
static BOOL GetSelectedRuleLine(wchar_t *out,size_t cch,BOOL *disabled)
{
 int visible=(int)SendMessageW(g_app.ruleList,LB_GETCURSEL,0,0);if(visible==LB_ERR||visible<0||visible>=g_ruleVisibleCount)return FALSE;
 if(g_ruleVisibleFromSource[visible]){
  int index=g_ruleVisibleSourceMap[visible];if(index<0||index>=g_sourceVisibleCount)return FALSE;
  wcsncpy_s(out,cch,g_sourceVisibleLines[index],_TRUNCATE);*disabled=FALSE;g_app.selectedSourceRule=TRUE;return TRUE;
 }
 g_app.selectedSourceRule=FALSE;
 int lineIndex=g_ruleVisibleMap[visible];wchar_t *text=CurrentRuleText();int start=g_ruleLineStart[lineIndex],end=g_ruleLineEnd[lineIndex];
 size_t n=(size_t)(end-start);if(n>=cch)return FALSE;memcpy(out,text+start,n*sizeof(wchar_t));out[n]=L'\0';TrimRule(out);
 const wchar_t *prefix=DisabledRulePrefix();size_t prefixLength=wcslen(prefix);*disabled=_wcsnicmp(out,prefix,prefixLength)==0;
 if(*disabled)memmove(out,out+prefixLength,(wcslen(out+prefixLength)+1)*sizeof(wchar_t));
 return TRUE;
}
static BOOL ToggleSourceRule(HWND hwnd)
{
 wchar_t rule[512];BOOL ignored=FALSE;
 if(!GetSelectedRuleLine(rule,_countof(rule),&ignored)||!g_app.selectedSourceRule)return FALSE;
 wchar_t *text=CurrentDisabledSourceText();size_t length=wcsnlen_s(text,MAX_RULE_TEXT),position=0;int begin=0;BOOL found=FALSE;
 BOOL enable=IsSourceRuleDisabled(rule);wchar_t output[MAX_RULE_TEXT];
 while((size_t)begin<length){
  int end=begin;while((size_t)end<length&&text[end]!=L'\n')end++;
  int after=end+((size_t)end<length?1:0);wchar_t line[512];size_t count=(size_t)(end-begin);if(count>=_countof(line))count=_countof(line)-1;
  memcpy(line,text+begin,count*sizeof(wchar_t));line[count]=L'\0';TrimRule(line);
  if(wcscmp(line,rule)==0){found=TRUE;}
  else{size_t keep=(size_t)(after-begin);if(position+keep>=MAX_RULE_TEXT){MessageBoxW(hwnd,L"The disabled source rule list is full.",APP_TITLE,MB_ICONWARNING);return FALSE;}memcpy(output+position,text+begin,keep*sizeof(wchar_t));position+=keep;}
  begin=after;
 }
 if(!enable&&!found){
  size_t ruleLength=wcslen(rule);
  if(position&&output[position-1]!=L'\n'){if(position+2>=MAX_RULE_TEXT){MessageBoxW(hwnd,L"The disabled source rule list is full.",APP_TITLE,MB_ICONWARNING);return FALSE;}output[position++]=L'\r';output[position++]=L'\n';}
  if(position+ruleLength+3>=MAX_RULE_TEXT){MessageBoxW(hwnd,L"The disabled source rule list is full.",APP_TITLE,MB_ICONWARNING);return FALSE;}
  memcpy(output+position,rule,ruleLength*sizeof(wchar_t));position+=ruleLength;output[position++]=L'\r';output[position++]=L'\n';
 }
 output[position]=L'\0';wcsncpy_s(text,MAX_RULE_TEXT,output,_TRUNCATE);
 Settings_SaveRuleFiles(&g_app.settings);g_app.configurationDirty=TRUE;g_app.settings.configurationDirty=TRUE;Settings_Save(&g_app.settings);
 wcscpy_s(g_app.status,256,enable?L"Source rule enabled; apply protection to update Windows.":L"Source rule disabled; apply protection to update Windows.");
 RebuildRuleList(hwnd);UI_UpdateControls(hwnd);InvalidateRect(hwnd,NULL,TRUE);
 return TRUE;
}
static void LoadSelectedRule(HWND hwnd)
{
 wchar_t line[512],domain[DOMAIN_CAP]=L"",target[IP_CAP]=L"";BOOL disabled=FALSE;
 if(!GetSelectedRuleLine(line,_countof(line),&disabled))return;
 wchar_t *context=NULL;wchar_t *first=wcstok_s(line,L" \t",&context);wchar_t *second=wcstok_s(NULL,L" \t",&context);
 if(g_app.selectedRuleType==2){if(first&&second){wcsncpy_s(target,IP_CAP,first,_TRUNCATE);wcsncpy_s(domain,DOMAIN_CAP,second,_TRUNCATE);}}
 else if(first&&second&&(RuleIpValid(first)||_wcsicmp(first,L"0.0.0.0")==0)){wcsncpy_s(domain,DOMAIN_CAP,second,_TRUNCATE);}
 else if(first)wcsncpy_s(domain,DOMAIN_CAP,first,_TRUNCATE);
 SetWindowTextW(g_app.ruleDomainEdit,domain);SetWindowTextW(g_app.ruleTargetEdit,target);
 UI_UpdateControls(g_app.window);
 (void)hwnd;
}
static void CopySelectedRule(HWND hwnd)
{
 wchar_t line[MAX_RULE_TEXT];BOOL disabled=FALSE;
 if(!GetSelectedRuleLine(line,_countof(line),&disabled)){MessageBoxW(hwnd,L"Select a rule to copy.",APP_TITLE,MB_ICONINFORMATION);return;}
 size_t bytes=(wcslen(line)+1)*sizeof(wchar_t);HGLOBAL memory=GlobalAlloc(GMEM_MOVEABLE,bytes);
 if(!memory){MessageBoxW(hwnd,L"Could not copy this rule.",APP_TITLE,MB_ICONWARNING);return;}
 wchar_t *copy=(wchar_t*)GlobalLock(memory);if(!copy){GlobalFree(memory);MessageBoxW(hwnd,L"Could not copy this rule.",APP_TITLE,MB_ICONWARNING);return;}
 memcpy(copy,line,bytes);GlobalUnlock(memory);
 if(!OpenClipboard(hwnd)){GlobalFree(memory);MessageBoxW(hwnd,L"The clipboard is busy. Try again.",APP_TITLE,MB_ICONWARNING);return;}
 EmptyClipboard();HGLOBAL previous=SetClipboardData(CF_UNICODETEXT,memory);CloseClipboard();
 if(!previous){GlobalFree(memory);MessageBoxW(hwnd,L"Could not copy this rule.",APP_TITLE,MB_ICONWARNING);}
}
static void SaveSourceRuleOverride(HWND hwnd)
{
 wchar_t original[512],domain[DOMAIN_CAP],target[IP_CAP],replacement[DOMAIN_CAP+IP_CAP+40];BOOL ignored=FALSE;
 if(!GetSelectedRuleLine(original,_countof(original),&ignored))return;
 GetWindowTextW(g_app.ruleDomainEdit,domain,DOMAIN_CAP);GetWindowTextW(g_app.ruleTargetEdit,target,IP_CAP);TrimRule(domain);TrimRule(target);
 if(!RuleDomainValid(domain,g_app.selectedRuleType==1)||(g_app.selectedRuleType==2&&!RuleIpValid(target))){MessageBoxW(hwnd,g_app.selectedRuleType==2?L"Enter a valid domain and IP address.":L"Enter a valid domain name.",APP_TITLE,MB_ICONWARNING);return;}
 if(g_app.selectedRuleType==2)_snwprintf_s(replacement,_countof(replacement),_TRUNCATE,L"%s %s",target,domain);else wcsncpy_s(replacement,_countof(replacement),domain,_TRUNCATE);
 wchar_t *text=CurrentRuleText();size_t length=wcsnlen_s(text,MAX_RULE_TEXT),addLength=wcslen(replacement);
 size_t separator=(length&&text[length-1]!=L'\n')?2:0;
 if(length+separator+addLength+3>=MAX_RULE_TEXT){MessageBoxW(hwnd,L"This list has reached its storage limit.",APP_TITLE,MB_ICONWARNING);return;}
 if(!IsSourceRuleDisabled(original)&&!ToggleSourceRule(hwnd))return;
 size_t position=length;if(separator){text[position++]=L'\r';text[position++]=L'\n';}
 memcpy(text+position,replacement,addLength*sizeof(wchar_t));position+=addLength;text[position++]=L'\r';text[position++]=L'\n';text[position]=L'\0';
 Settings_SaveRuleFiles(&g_app.settings);g_app.configurationDirty=TRUE;g_app.settings.configurationDirty=TRUE;Settings_Save(&g_app.settings);
 wcscpy_s(g_app.status,256,L"Saved as a custom rule; apply protection to update Windows.");
 RebuildRuleList(hwnd);UI_UpdateControls(hwnd);InvalidateRect(hwnd,NULL,TRUE);
}
static void ReplaceSelectedRule(HWND hwnd,int action)
{
 if(g_app.selectedSourceRule&&action==1){SaveSourceRuleOverride(hwnd);return;}
 if(g_app.selectedSourceRule&&action==2){wchar_t original[512];BOOL ignored=FALSE;if(GetSelectedRuleLine(original,_countof(original),&ignored)&&!IsSourceRuleDisabled(original))ToggleSourceRule(hwnd);return;}
 if(g_app.selectedSourceRule&&action!=0){MessageBoxW(hwnd,L"Use the source rule controls or save it as a custom override.",APP_TITLE,MB_ICONINFORMATION);return;}
 BOOL preserveDisabled=(action==1);
 wchar_t *text=CurrentRuleText();size_t length=wcsnlen_s(text,MAX_RULE_TEXT);
 int visible=(int)SendMessageW(g_app.ruleList,LB_GETCURSEL,0,0);int selectedLine=-1;
 if(visible!=LB_ERR&&visible>=0&&visible<g_ruleVisibleCount)selectedLine=g_ruleVisibleMap[visible];
 wchar_t domain[DOMAIN_CAP],target[IP_CAP],replacement[DOMAIN_CAP+IP_CAP+40];
 if(action==0)selectedLine=-1;
 if(action==0||action==1){GetWindowTextW(g_app.ruleDomainEdit,domain,DOMAIN_CAP);GetWindowTextW(g_app.ruleTargetEdit,target,IP_CAP);TrimRule(domain);TrimRule(target);
  if(!RuleDomainValid(domain,g_app.selectedRuleType==1)||(g_app.selectedRuleType==2&&!RuleIpValid(target))){MessageBoxW(hwnd,g_app.selectedRuleType==2?L"Enter a valid domain and IP address.":L"Enter a valid domain name.",APP_TITLE,MB_ICONWARNING);return;}
  if(g_app.selectedRuleType==2)_snwprintf_s(replacement,_countof(replacement),_TRUNCATE,L"%s %s",target,domain);else wcsncpy_s(replacement,_countof(replacement),domain,_TRUNCATE);
 }else replacement[0]=L'\0';
 if(action==1&&preserveDisabled){if(selectedLine<0)return;wchar_t existing[512];BOOL disabled=FALSE;if(GetSelectedRuleLine(existing,_countof(existing),&disabled)){if(disabled){wchar_t stored[DOMAIN_CAP+IP_CAP+40];_snwprintf_s(stored,_countof(stored),_TRUNCATE,L"%s%s",DisabledRulePrefix(),replacement);wcsncpy_s(replacement,_countof(replacement),stored,_TRUNCATE);}} }
 if(action==2&&selectedLine<0)return;
 if(action==3){if(selectedLine<0)return;wchar_t existing[512];BOOL disabled=FALSE;if(!GetSelectedRuleLine(existing,_countof(existing),&disabled))return;
  if(!disabled)_snwprintf_s(replacement,_countof(replacement),_TRUNCATE,L"%s%s",DisabledRulePrefix(),existing);else wcsncpy_s(replacement,_countof(replacement),existing,_TRUNCATE);action=1;
 }
 int start=selectedLine>=0?g_ruleLineStart[selectedLine]:(int)length;
 int end=selectedLine>=0?g_ruleLineEnd[selectedLine]:(int)length;
 BOOL hadNewline=selectedLine>=0&&(size_t)end<length&&text[end]==L'\n';
 wchar_t output[MAX_RULE_TEXT];size_t before=(size_t)start,after=selectedLine>=0?(size_t)end+(hadNewline?1:0):length;
 size_t replLen=wcslen(replacement);size_t prefixLen=before;
 if(action==2)replLen=0;
 if(selectedLine<0&&length){if(text[length-1]!=L'\n'){if(prefixLen+2>=MAX_RULE_TEXT){MessageBoxW(hwnd,L"This list has reached its storage limit.",APP_TITLE,MB_ICONWARNING);return;}output[prefixLen++]=L'\r';output[prefixLen++]=L'\n';}}
 if(prefixLen+replLen+(length-after)+3>MAX_RULE_TEXT){MessageBoxW(hwnd,L"This list has reached its storage limit.",APP_TITLE,MB_ICONWARNING);return;}
 memcpy(output,text,before*sizeof(wchar_t));size_t pos=before;
 if(selectedLine<0&&prefixLen>before){output[pos++]=L'\r';output[pos++]=L'\n';}
 if(replLen){memcpy(output+pos,replacement,replLen*sizeof(wchar_t));pos+=replLen;if(hadNewline||selectedLine<0){output[pos++]=L'\r';output[pos++]=L'\n';}}
 if(length>after){memcpy(output+pos,text+after,(length-after)*sizeof(wchar_t));pos+=length-after;}
 output[pos]=L'\0';wcsncpy_s(text,MAX_RULE_TEXT,output,_TRUNCATE);Settings_SaveRuleFiles(&g_app.settings);g_app.configurationDirty=TRUE;g_app.settings.configurationDirty=TRUE;Settings_Save(&g_app.settings);
 SetWindowTextW(g_app.ruleDomainEdit,L"");SetWindowTextW(g_app.ruleTargetEdit,L"");RebuildRuleList(hwnd);UI_UpdateControls(hwnd);InvalidateRect(hwnd,NULL,TRUE);
}
static void UpdatePageText(void)
{
 if(!IsWindow(g_app.pageText))return;
 if(g_app.page==PAGE_HELP){
  const wchar_t *content[]={
   L"How AdAway works\r\n\r\nAdAway downloads host lists and combines them with your custom rules. When protection is applied, Windows maps blocked hostnames to the redirection address (127.0.0.1 by default, configurable in Preferences) in its hosts file. Administrator approval is requested only when the protected file needs to change.\r\n\r\nBlocked rules stop a domain. Allowed rules take priority over matching block rules. Redirected rules map a domain to the IP address you choose.\r\n\r\nAdd HTTPS URLs or local hosts files as sources, then choose Download and apply on the home screen.",
   L"Common problems\r\n\r\nA source could not be read\r\nFor URL sources, check that the address starts with https:// and the site is reachable. For file sources, select an existing hosts or text file. Use Check sources on the home screen to check enabled sources.\r\n\r\nA site stopped working\r\nAdd the needed hostname to Allowed, then apply protection again.\r\n\r\nChanges do not appear right away\r\nAdAway flushes the Windows DNS cache after applying or restoring the hosts file. Restart the affected application if it keeps an older connection open.\r\n\r\nProtection could not be applied\r\nApprove the Windows administrator prompt and make sure the hosts file is not locked by another program.",
   L"Windows edition\r\n\r\nThis portable Windows build uses the Windows hosts file. The Android VPN service and Android root APIs are not Windows features, so they are not offered as working modes here.\r\n\r\nThe hosts-file method changes name resolution for every application on this computer. It does not record each DNS request. The DNS page can open the current Windows resolver cache for inspection, but that cache is not a request history.\r\n\r\nSource checks verify enabled HTTPS URLs and local files are available. Download and apply fetches or reads the lists, merges them with your rules, and updates the managed section of the hosts file. Source rules appear in the lists after they have been applied. Your original file is saved before the first change."
  };
  SetWindowTextW(g_app.pageText,content[g_app.helpTab<0||g_app.helpTab>2?0:g_app.helpTab]);
 }else if(g_app.page==PAGE_LOG){
  SetWindowTextW(g_app.pageText,L"DNS request log\r\n\r\nThe Windows hosts-file method changes name resolution but does not expose a per-request history to AdAway. No request log is being recorded by this build.\r\n\r\nYou can inspect the Windows DNS resolver cache below. It shows cached answers, not a complete history of requests.");
 }
}

static void FillCircle(HDC dc,int cx,int cy,int radius,COLORREF color);
static BOOL IsPrefPage(AppPage page){return page==PAGE_PREFERENCES||page==PAGE_PREF_UPDATE||page==PAGE_PREF_HOSTS||page==PAGE_PREF_BACKUP;}

/* Preferences are rows with a title and a summary, grouped by category, like the Android PreferenceScreens. */
typedef struct{int id;int kind;wchar_t title[96];wchar_t summary[200];BOOL on;}PrefRow;
enum{ROW_HEADER=0,ROW_ITEM=1,ROW_SWITCH=2};
static void PrefAdd(PrefRow *rows,int *count,int kind,int id,const wchar_t *title,const wchar_t *summary,BOOL on)
{
 if(*count>=24)return;
 PrefRow *row=&rows[(*count)++];row->id=id;row->kind=kind;row->on=on;
 wcsncpy_s(row->title,_countof(row->title),title,_TRUNCATE);wcsncpy_s(row->summary,_countof(row->summary),summary?summary:L"",_TRUNCATE);
}
static int BuildPrefRows(PrefRow *rows)
{
 int n=0;
 if(g_app.page==PAGE_PREFERENCES){
  PrefAdd(rows,&n,ROW_HEADER,0,L"General",NULL,FALSE);
  PrefAdd(rows,&n,ROW_ITEM,ID_PREF_THEME,L"Dark theme",g_app.settings.themeMode==1?L"Light":g_app.settings.themeMode==2?L"Dark":L"System default",FALSE);
  PrefAdd(rows,&n,ROW_ITEM,ID_PREF_GO_UPDATE,L"Automatic updates",NULL,FALSE);
  PrefAdd(rows,&n,ROW_HEADER,0,L"Ad blocking",NULL,FALSE);
  PrefAdd(rows,&n,ROW_ITEM,ID_PREF_GO_HOSTS,L"Windows hosts file ad blocker",NULL,FALSE);
  PrefAdd(rows,&n,ROW_SWITCH,ID_PREF_IPV6,L"Enable IPv6 support",NULL,g_app.settings.enableIpv6);
  PrefAdd(rows,&n,ROW_ITEM,ID_PREF_GO_BACKUP,L"Backup / restore block rules",NULL,FALSE);
 }else if(g_app.page==PAGE_PREF_UPDATE){
  PrefAdd(rows,&n,ROW_HEADER,0,L"Hosts updates",NULL,FALSE);
  PrefAdd(rows,&n,ROW_SWITCH,ID_UPDATE_ON_START,L"Check for update at startup",NULL,g_app.settings.checkSourcesOnStart);
  PrefAdd(rows,&n,ROW_SWITCH,ID_PREF_DAILY,L"Periodically check for update",L"Uses a daily Windows scheduled task (administrator approval)",g_app.settings.dailyUpdate);
  PrefAdd(rows,&n,ROW_SWITCH,ID_PREF_SYNC,L"Sync on update",L"Download and apply new hosts files automatically",g_app.settings.syncOnUpdate);
 }else if(g_app.page==PAGE_PREF_HOSTS){
  PrefAdd(rows,&n,ROW_HEADER,0,L"Hosts install",NULL,FALSE);
  PrefAdd(rows,&n,ROW_ITEM,ID_OPEN_HOSTS,L"Open hosts file",NULL,FALSE);
  PrefAdd(rows,&n,ROW_ITEM,ID_RESTORE,L"Restore original hosts file",L"Remove the AdAway entries from the Windows hosts file",FALSE);
  PrefAdd(rows,&n,ROW_ITEM,ID_CHOOSE_METHOD,L"Change protection method",NULL,FALSE);
  PrefAdd(rows,&n,ROW_HEADER,0,L"Redirection",NULL,FALSE);
  PrefAdd(rows,&n,ROW_ITEM,ID_PREF_EDIT4,L"Configure IPv4 redirection",g_app.settings.redirectIpv4,FALSE);
  PrefAdd(rows,&n,ROW_ITEM,ID_PREF_EDIT6,L"Configure IPv6 redirection",g_app.settings.redirectIpv6,FALSE);
 }else if(g_app.page==PAGE_PREF_BACKUP){
  PrefAdd(rows,&n,ROW_ITEM,ID_BACKUP_EXPORT,L"Backup",L"Back up your block rules and source settings to a file",FALSE);
  PrefAdd(rows,&n,ROW_ITEM,ID_BACKUP_IMPORT,L"Restore",L"Restore your block rules from a backup file",FALSE);
 }
 return n;
}
static int PrefRowHeight(const PrefRow *row){return row->kind==ROW_HEADER?44:64;}
static const wchar_t *PrefPageTitle(void)
{
 switch(g_app.page){
  case PAGE_PREF_UPDATE:return L"Updates";
  case PAGE_PREF_HOSTS:return L"Windows hosts file ad blocker";
  case PAGE_PREF_BACKUP:return L"Backup & restore";
  default:return L"Preferences";
 }
}
static void DrawPrefPage(HDC dc,int width,int height)
{
 PrefRow rows[24];int count=BuildPrefRows(rows),y=112;
 COLORREF accent=g_lightTheme?RED:RGB(239,83,80);
 Text(dc,24,68,PrefPageTitle(),22,FG,TRUE);
 for(int i=0;i<count;i++){
  const PrefRow *row=&rows[i];int rowH=PrefRowHeight(row);
  if(row->kind==ROW_HEADER){Text(dc,24,y+16,row->title,14,accent,TRUE);y+=rowH;continue;}
  if(row->summary[0]){Text(dc,24,y+9,row->title,17,FG,FALSE);Text(dc,24,y+35,row->summary,14,MUTED,FALSE);}
  else Text(dc,24,y+20,row->title,17,FG,FALSE);
  if(row->kind==ROW_SWITCH){
   int x=width-24-44,ty=y+22;
   CardColor(dc,x,ty,44,20,row->on?accent:MUTED);
   FillCircle(dc,row->on?x+34:x+10,ty+10,8,row->on?HDR:(g_lightTheme?CARD:BG));
  }
  y+=rowH;
 }
 if(g_app.page==PAGE_PREFERENCES){
  Text(dc,24,height-64,L"Ctrl+1 Overview  ·  Ctrl+2 Sources  ·  Ctrl+3 Lists  ·  Ctrl+4 Preferences",13,MUTED,FALSE);
  Text(dc,24,height-42,L"Ctrl+R Download and apply  ·  Ctrl+S Save",13,MUTED,FALSE);
 }
}
static int PrefHitTest(HWND hwnd,int pixelY)
{
 PrefRow rows[24];int count=BuildPrefRows(rows),y=112,target=UI_Unscale(pixelY);(void)hwnd;
 for(int i=0;i<count;i++){
  int rowH=PrefRowHeight(&rows[i]);
  if(target>=y&&target<y+rowH)return rows[i].kind==ROW_HEADER?0:rows[i].id;
  y+=rowH;
 }
 return 0;
}

typedef struct{const wchar_t *title,*label;wchar_t *value;size_t cch;}PromptData;
static INT_PTR CALLBACK PromptProc(HWND dlg,UINT msg,WPARAM wp,LPARAM lp)
{
 if(msg==WM_INITDIALOG){
  PromptData *d=(PromptData*)lp;SetWindowLongPtrW(dlg,GWLP_USERDATA,lp);SetWindowTextW(dlg,d->title);
  SetDlgItemTextW(dlg,101,d->label);SetDlgItemTextW(dlg,102,d->value);
  SendDlgItemMessageW(dlg,102,EM_SETSEL,0,-1);SetFocus(GetDlgItem(dlg,102));return FALSE;
 }
 if(msg==WM_COMMAND){
  if(LOWORD(wp)==IDOK){PromptData *d=(PromptData*)GetWindowLongPtrW(dlg,GWLP_USERDATA);GetDlgItemTextW(dlg,102,d->value,(int)d->cch);EndDialog(dlg,IDOK);return TRUE;}
  if(LOWORD(wp)==IDCANCEL){EndDialog(dlg,IDCANCEL);return TRUE;}
 }
 return FALSE;
}
static WORD *PromptAlign(WORD *p){return (WORD*)(((ULONG_PTR)p+3)&~(ULONG_PTR)3);}
static WORD *PromptItem(WORD *p,DWORD style,short x,short y,short cx,short cy,WORD id,WORD atom,const wchar_t *text)
{
 p=PromptAlign(p);DLGITEMTEMPLATE *item=(DLGITEMTEMPLATE*)p;
 item->style=style|WS_CHILD|WS_VISIBLE;item->dwExtendedStyle=0;item->x=x;item->y=y;item->cx=cx;item->cy=cy;item->id=id;
 p=(WORD*)(item+1);*p++=0xFFFF;*p++=atom;
 size_t n=wcslen(text)+1;memcpy(p,text,n*sizeof(wchar_t));p+=n;*p++=0;
 return p;
}
/* Small modal text prompt built in memory (replaces the Android EditText preference dialog). */
static BOOL PromptText(HWND owner,const wchar_t *title,const wchar_t *label,wchar_t *value,size_t cch)
{
 BYTE buffer[1024];ZeroMemory(buffer,sizeof(buffer));
 DLGTEMPLATE *t=(DLGTEMPLATE*)buffer;
 t->style=DS_MODALFRAME|DS_CENTER|DS_SETFONT|WS_POPUP|WS_CAPTION|WS_SYSMENU;t->cdit=4;t->cx=220;t->cy=76;
 WORD *p=(WORD*)(t+1);*p++=0;*p++=0;*p++=0;*p++=9;
 memcpy(p,L"Segoe UI",sizeof(L"Segoe UI"));p+=sizeof(L"Segoe UI")/sizeof(wchar_t);
 p=PromptItem(p,SS_LEFT,10,8,200,10,101,0x0082,L"");
 p=PromptItem(p,ES_AUTOHSCROLL|WS_BORDER|WS_TABSTOP,10,22,200,14,102,0x0081,L"");
 p=PromptItem(p,BS_DEFPUSHBUTTON|WS_TABSTOP,100,50,50,16,IDOK,0x0080,L"OK");
 p=PromptItem(p,BS_PUSHBUTTON|WS_TABSTOP,160,50,50,16,IDCANCEL,0x0080,L"Cancel");
 PromptData data={title,label,value,cch};
 return DialogBoxIndirectParamW(GetModuleHandleW(NULL),t,owner,PromptProc,(LPARAM)&data)==IDOK;
}

static void CreatePageControls(HWND hwnd)
{
 if(g_app.page==PAGE_SETUP){
  Add(hwnd,L"BUTTON",L"Use Windows hosts file",BS_PUSHBUTTON|BS_OWNERDRAW|WS_TABSTOP,ID_CHOOSE_METHOD);
  Add(hwnd,L"BUTTON",L"VPN mode unavailable",BS_PUSHBUTTON|BS_OWNERDRAW|WS_TABSTOP,ID_VPN_METHOD);
 }else if(g_app.page==PAGE_SOURCES){
  Add(hwnd,L"BUTTON",L"‹  AdAway",BS_PUSHBUTTON,ID_HOME);
  g_app.sourceList=Add(hwnd,L"LISTBOX",L"",LBS_NOTIFY|WS_VSCROLL|WS_BORDER,1);
  for(int i=0;i<g_app.settings.sourceCount;i++){
   wchar_t row[1100],status[96],count[40];
   SourceStatusText(&g_app.settings.sources[i],status,_countof(status));SourceHostCount(&g_app.settings.sources[i],count,_countof(count));
   _snwprintf_s(row,_countof(row),_TRUNCATE,L"%s%s  [%s · %s]  ·  %s%s%s  —  %s",g_app.settings.sources[i].enabled?L"✓  ":L"○  ",g_app.settings.sources[i].name,SourceTypeName(&g_app.settings.sources[i]),g_app.settings.sources[i].localFile?L"FILE":L"URL",status,count[0]?L"  ·  ":L"",count,g_app.settings.sources[i].url);
   SendMessageW(g_app.sourceList,LB_ADDSTRING,0,(LPARAM)row);
  }
  if(g_app.selectedSource>=0&&g_app.selectedSource<g_app.settings.sourceCount){
   HostSource *source=&g_app.settings.sources[g_app.selectedSource];
   SendMessageW(g_app.sourceList,LB_SETCURSEL,g_app.selectedSource,0);
   g_app.sourceNameEdit=Add(hwnd,L"EDIT",source->name,ES_AUTOHSCROLL|WS_BORDER,2);
   g_app.sourceUrlEdit=Add(hwnd,L"EDIT",source->url,ES_AUTOHSCROLL|WS_BORDER,3);
   Add(hwnd,L"BUTTON",SourceLocationName(source),BS_PUSHBUTTON,ID_SOURCE_LOCATION_TYPE);
  }else{
   g_app.sourceNameEdit=Add(hwnd,L"EDIT",L"",ES_AUTOHSCROLL|WS_BORDER,2);
   g_app.sourceUrlEdit=Add(hwnd,L"EDIT",L"",ES_AUTOHSCROLL|WS_BORDER,3);
   Add(hwnd,L"BUTTON",L"Location: URL",BS_PUSHBUTTON,ID_SOURCE_LOCATION_TYPE);
  }
  SendMessageW(g_app.sourceNameEdit,EM_SETCUEBANNER,TRUE,(LPARAM)L"Label");
  SendMessageW(g_app.sourceUrlEdit,EM_SETCUEBANNER,TRUE,(LPARAM)L"HTTPS URL or local hosts file path");
  Add(hwnd,L"BUTTON",L"Browse…",BS_PUSHBUTTON,ID_SOURCE_BROWSE);
  Add(hwnd,L"BUTTON",L"Add source",BS_PUSHBUTTON,ID_ADD);
  Add(hwnd,L"BUTTON",L"Save source",BS_PUSHBUTTON,ID_SAVE);
  Add(hwnd,L"BUTTON",L"Enable / disable",BS_PUSHBUTTON,ID_TOGGLE_SOURCE);
  Add(hwnd,L"BUTTON",L"Delete",BS_PUSHBUTTON,ID_SOURCE_DELETE);
  if(g_app.selectedSource>=0&&g_app.selectedSource<g_app.settings.sourceCount)
   {wchar_t format[48];_snwprintf_s(format,48,_TRUNCATE,L"List format: %s",SourceTypeName(&g_app.settings.sources[g_app.selectedSource]));Add(hwnd,L"BUTTON",format,BS_PUSHBUTTON,ID_SOURCE_TYPE);}
  else Add(hwnd,L"BUTTON",L"List format: Block",BS_PUSHBUTTON,ID_SOURCE_TYPE);
  {BOOL on=g_app.selectedSource>=0&&g_app.selectedSource<g_app.settings.sourceCount&&g_app.settings.sources[g_app.selectedSource].redirectList;
   Add(hwnd,L"BUTTON",on?L"Apply redirected hosts: On":L"Apply redirected hosts: Off",BS_PUSHBUTTON,ID_SOURCE_REDIRECT);}
 }else if(g_app.page==PAGE_RULES){
  Add(hwnd,L"BUTTON",L"‹  AdAway",BS_PUSHBUTTON,ID_HOME);
  Add(hwnd,L"BUTTON",L"Blocked",BS_PUSHBUTTON,ID_RULE_BLOCKED);
  Add(hwnd,L"BUTTON",L"Allowed",BS_PUSHBUTTON,ID_RULE_ALLOWED);
  Add(hwnd,L"BUTTON",L"Redirected",BS_PUSHBUTTON,ID_RULE_REDIRECTED);
  Add(hwnd,L"BUTTON",g_app.includeSourceRules?L"Toggle sources: On":L"Toggle sources: Off",BS_PUSHBUTTON,ID_RULE_SOURCE_TOGGLE);
  g_app.ruleSearch=Add(hwnd,L"EDIT",L"",ES_AUTOHSCROLL|WS_BORDER,ID_RULE_SEARCH);
  SendMessageW(g_app.ruleSearch,EM_SETCUEBANNER,TRUE,(LPARAM)L"Search hostname…");
  g_app.ruleList=Add(hwnd,L"LISTBOX",L"",LBS_NOTIFY|WS_VSCROLL|WS_BORDER|LBS_NOINTEGRALHEIGHT,ID_RULE_LIST);
  Add(hwnd,L"BUTTON",L"‹ Previous source page",BS_PUSHBUTTON,ID_RULE_SOURCE_PREVIOUS);
  Add(hwnd,L"BUTTON",L"Next source page ›",BS_PUSHBUTTON,ID_RULE_SOURCE_NEXT);
  g_app.ruleDomainEdit=Add(hwnd,L"EDIT",L"",ES_AUTOHSCROLL|WS_BORDER,ID_RULE_DOMAIN);
  g_app.ruleTargetEdit=Add(hwnd,L"EDIT",L"",ES_AUTOHSCROLL|WS_BORDER,ID_RULE_TARGET);
  SendMessageW(g_app.ruleDomainEdit,EM_SETCUEBANNER,TRUE,(LPARAM)(g_app.selectedRuleType==1?L"example.com or *.example.com":L"example.com"));
  SendMessageW(g_app.ruleTargetEdit,EM_SETCUEBANNER,TRUE,(LPARAM)L"IPv4 or IPv6 address");
  Add(hwnd,L"BUTTON",L"Add host",BS_PUSHBUTTON,ID_RULE_ADD);
  Add(hwnd,L"BUTTON",L"Save selected",BS_PUSHBUTTON,ID_RULE_SAVE);
  Add(hwnd,L"BUTTON",L"Enable / disable",BS_PUSHBUTTON,ID_RULE_TOGGLE);
  Add(hwnd,L"BUTTON",L"Delete",BS_PUSHBUTTON,ID_RULE_DELETE);
  Add(hwnd,L"BUTTON",L"Copy",BS_PUSHBUTTON,ID_RULE_COPY);
  RebuildRuleList(hwnd);
 }else if(g_app.page==PAGE_SYNC||g_app.page==PAGE_WELCOME_SUPPORT){
  Add(hwnd,L"BUTTON",L"Back",BS_PUSHBUTTON,ID_WELCOME_BACK);
  Add(hwnd,L"BUTTON",g_app.page==PAGE_SYNC?L"Next":L"Finish",BS_PUSHBUTTON,ID_WELCOME_NEXT);
  if(g_app.page==PAGE_SYNC)Add(hwnd,L"BUTTON",L"Retry",BS_PUSHBUTTON,ID_WELCOME_RETRY);
  else Add(hwnd,L"BUTTON",L"Donate on PayPal",BS_PUSHBUTTON,ID_SUPPORT_PAYPAL);
 }else if(IsPrefPage(g_app.page)){
  Add(hwnd,L"BUTTON",g_app.page==PAGE_PREFERENCES?L"‹  AdAway":L"‹  Preferences",BS_PUSHBUTTON,ID_HOME);
 }else if(g_app.page==PAGE_HELP){
  Add(hwnd,L"BUTTON",L"‹  AdAway",BS_PUSHBUTTON,ID_HOME);
  Add(hwnd,L"BUTTON",L"FAQ",BS_PUSHBUTTON,ID_HELP_FAQ);
  Add(hwnd,L"BUTTON",L"Common problems",BS_PUSHBUTTON,ID_HELP_PROBLEMS);
  Add(hwnd,L"BUTTON",L"Windows edition",BS_PUSHBUTTON,ID_HELP_WINDOWS);
  g_app.pageText=Add(hwnd,L"EDIT",L"",ES_MULTILINE|ES_AUTOVSCROLL|ES_READONLY|WS_VSCROLL|WS_BORDER,ID_PAGE_TEXT);
  UpdatePageText();
 }else if(g_app.page==PAGE_LOG){
  Add(hwnd,L"BUTTON",L"‹  AdAway",BS_PUSHBUTTON,ID_HOME);
  Add(hwnd,L"BUTTON",L"Open DNS cache",BS_PUSHBUTTON,ID_LOG_REFRESH);
  g_app.pageText=Add(hwnd,L"EDIT",L"",ES_MULTILINE|ES_AUTOVSCROLL|ES_READONLY|WS_VSCROLL|WS_BORDER,ID_PAGE_TEXT);
  UpdatePageText();
 }else if(g_app.page==PAGE_SUPPORT){
  Add(hwnd,L"BUTTON",L"‹  AdAway",BS_PUSHBUTTON,ID_HOME);
  Add(hwnd,L"BUTTON",L"Donate on PayPal",BS_PUSHBUTTON,ID_SUPPORT_PAYPAL);
  Add(hwnd,L"BUTTON",L"Become a sponsor",BS_PUSHBUTTON,ID_SUPPORT_SPONSOR);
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
  g_app.page==PAGE_RULES?IsWindow(g_app.ruleList):
  (g_app.page==PAGE_HELP||g_app.page==PAGE_LOG)?IsWindow(g_app.pageText):
  (g_app.page==PAGE_SYNC||g_app.page==PAGE_WELCOME_SUPPORT)?IsWindow(GetDlgItem(hwnd,ID_WELCOME_NEXT)):
  g_app.page==PAGE_SUPPORT?IsWindow(GetDlgItem(hwnd,ID_SUPPORT_PAYPAL)):IsWindow(GetDlgItem(hwnd,ID_HOME));
 if(!controlsReady){ClearControls(hwnd);CreatePageControls(hwnd);}
 int contentW=w-2*p;if(contentW<320)contentW=320;
 Place(GetDlgItem(hwnd,ID_HOME),p,12,130,36);
 if(g_app.page==PAGE_SOURCES){
  int listH=h-430;if(listH<140)listH=140;if(listH>340)listH=340;
  int detailsY=132+listH+16;
  Place(g_app.sourceList,p,132,contentW,listH);
  Place(g_app.sourceNameEdit,p,detailsY+28,contentW,32);
  Place(g_app.sourceUrlEdit,p,detailsY+68,contentW,32);
  int modeGap=8,policyW=contentW<450?contentW*38/100:180,locationW=contentW<450?contentW*34/100:180;
  if(policyW+locationW+2*modeGap>contentW){policyW=contentW/3;locationW=contentW/3;}
  Place(GetDlgItem(hwnd,ID_SOURCE_TYPE),p,detailsY+108,policyW,34);
  Place(GetDlgItem(hwnd,ID_SOURCE_LOCATION_TYPE),p+policyW+modeGap,detailsY+108,locationW,34);
  Place(GetDlgItem(hwnd,ID_SOURCE_BROWSE),p+policyW+locationW+2*modeGap,detailsY+108,contentW-policyW-locationW-2*modeGap,34);
  Place(GetDlgItem(hwnd,ID_SOURCE_REDIRECT),p,detailsY+148,contentW<450?contentW:300,34);
  int groupW=450;if(groupW>contentW)groupW=contentW;
  int buttonX=p+(contentW-groupW)/2;
  int sourceButtonGap=8,sourceButtonW=(groupW-3*sourceButtonGap)/4,sourceButtonY=h-52;
  Place(GetDlgItem(hwnd,ID_ADD),buttonX,sourceButtonY,sourceButtonW,38);
  Place(GetDlgItem(hwnd,ID_SAVE),buttonX+sourceButtonW+sourceButtonGap,sourceButtonY,sourceButtonW,38);
  Place(GetDlgItem(hwnd,ID_TOGGLE_SOURCE),buttonX+2*(sourceButtonW+sourceButtonGap),sourceButtonY,sourceButtonW,38);
  Place(GetDlgItem(hwnd,ID_SOURCE_DELETE),buttonX+3*(sourceButtonW+sourceButtonGap),sourceButtonY,groupW-3*(sourceButtonW+sourceButtonGap),38);
 }else if(g_app.page==PAGE_RULES){
  int gap=10,tabW=(contentW-2*gap)/3;
  Place(GetDlgItem(hwnd,ID_RULE_BLOCKED),p,120,tabW,38);
  Place(GetDlgItem(hwnd,ID_RULE_ALLOWED),p+tabW+gap,120,tabW,38);
  Place(GetDlgItem(hwnd,ID_RULE_REDIRECTED),p+2*(tabW+gap),120,contentW-2*(tabW+gap),38);
  Place(GetDlgItem(hwnd,ID_RULE_SOURCE_TOGGLE),p,168,200,32);
  Place(g_app.ruleSearch,p+210,168,contentW-210,32);
  Place(GetDlgItem(hwnd,ID_RULE_SOURCE_PREVIOUS),p,208,174,32);
  Place(GetDlgItem(hwnd,ID_RULE_SOURCE_NEXT),p+182,208,174,32);
  int listH=h-508;if(listH<120)listH=120;
  Place(g_app.ruleList,p,252,contentW,listH);
  int detailsY=252+listH+8;
  BOOL redirect=g_app.selectedRuleType==2;
  int fieldW=redirect?(contentW-gap)/2:contentW;
  Place(g_app.ruleDomainEdit,p,detailsY+19,fieldW,32);
  Place(g_app.ruleTargetEdit,p+fieldW+gap,detailsY+19,fieldW,32);
  ShowWindow(GetDlgItem(hwnd,ID_RULE_TARGET),redirect?SW_SHOW:SW_HIDE);
  int buttonGap=6,buttonW=(contentW-4*buttonGap)/5,buttonY=h-50;
  Place(GetDlgItem(hwnd,ID_RULE_ADD),p,buttonY,buttonW,38);
  Place(GetDlgItem(hwnd,ID_RULE_SAVE),p+buttonW+buttonGap,buttonY,buttonW,38);
  Place(GetDlgItem(hwnd,ID_RULE_TOGGLE),p+2*(buttonW+buttonGap),buttonY,buttonW,38);
  Place(GetDlgItem(hwnd,ID_RULE_DELETE),p+3*(buttonW+buttonGap),buttonY,buttonW,38);
  Place(GetDlgItem(hwnd,ID_RULE_COPY),p+4*(buttonW+buttonGap),buttonY,contentW-4*(buttonW+buttonGap),38);
 }else if(g_app.page==PAGE_SYNC||g_app.page==PAGE_WELCOME_SUPPORT){
  int by=h-64;
  Place(GetDlgItem(hwnd,ID_WELCOME_BACK),p,by,130,42);
  Place(GetDlgItem(hwnd,ID_WELCOME_NEXT),w-p-130,by,130,42);
  if(g_app.page==PAGE_SYNC){
   Place(GetDlgItem(hwnd,ID_WELCOME_RETRY),(w-160)/2,h/2+60,160,42);
   ShowWindow(GetDlgItem(hwnd,ID_WELCOME_RETRY),(!g_app.busy&&!g_app.protectionOn)?SW_SHOW:SW_HIDE);
   EnableWindow(GetDlgItem(hwnd,ID_WELCOME_NEXT),!g_app.busy);
  }else Place(GetDlgItem(hwnd,ID_SUPPORT_PAYPAL),(w-260)/2,h/2+20,260,46);
 }else if(g_app.page==PAGE_HELP){
  int gap=10,tabW=(contentW-2*gap)/3;
  Place(GetDlgItem(hwnd,ID_HELP_FAQ),p,108,tabW,38);
  Place(GetDlgItem(hwnd,ID_HELP_PROBLEMS),p+tabW+gap,108,tabW,38);
  Place(GetDlgItem(hwnd,ID_HELP_WINDOWS),p+2*(tabW+gap),108,contentW-2*(tabW+gap),38);
  Place(g_app.pageText,p,158,contentW,h-182);
 }else if(g_app.page==PAGE_LOG){
  Place(GetDlgItem(hwnd,ID_LOG_REFRESH),p,112,210,40);
  Place(g_app.pageText,p,170,contentW,h-194);
 }else if(g_app.page==PAGE_SUPPORT){
  Place(GetDlgItem(hwnd,ID_SUPPORT_PAYPAL),p+(contentW-310)/2,312,310,46);
  Place(GetDlgItem(hwnd,ID_SUPPORT_SPONSOR),p+(contentW-310)/2,372,310,46);
 }
 UI_UpdateControls(hwnd);
}
void UI_Refresh(HWND hwnd){InvalidateRect(hwnd,NULL,TRUE);}
void UI_SetPage(HWND hwnd,AppPage page){SaveEdits();ClearControls(hwnd);g_app.drawerOpen=FALSE;g_app.page=page;Layout(hwnd);InvalidateRect(hwnd,NULL,TRUE);}
void UI_UpdateControls(HWND hwnd)
{
 if(g_app.page==PAGE_RULES&&IsWindow(g_app.ruleList)){
  int selected=(int)SendMessageW(g_app.ruleList,LB_GETCURSEL,0,0);
  BOOL enabled=selected!=LB_ERR;
  BOOL sourceSelected=enabled&&selected<g_ruleVisibleCount&&g_ruleVisibleFromSource[selected];
  g_app.selectedSourceRule=sourceSelected;
  BOOL customEnabled=enabled&&!g_app.selectedSourceRule;
  BOOL sourceDisabled=sourceSelected&&IsSourceRuleDisabled(g_sourceVisibleLines[g_ruleVisibleSourceMap[selected]]);
  EnableWindow(GetDlgItem(hwnd,ID_RULE_SAVE),enabled);
  EnableWindow(GetDlgItem(hwnd,ID_RULE_TOGGLE),enabled);
  EnableWindow(GetDlgItem(hwnd,ID_RULE_DELETE),customEnabled||(sourceSelected&&!sourceDisabled));
  EnableWindow(GetDlgItem(hwnd,ID_RULE_COPY),enabled);
  SetWindowTextW(GetDlgItem(hwnd,ID_RULE_SAVE),sourceSelected?L"Save as custom override":L"Save selected");
  SetWindowTextW(GetDlgItem(hwnd,ID_RULE_DELETE),sourceSelected?L"Remove source rule":L"Delete");
  if(sourceSelected){
   int index=g_ruleVisibleSourceMap[selected];
   SetWindowTextW(GetDlgItem(hwnd,ID_RULE_TOGGLE),IsSourceRuleDisabled(g_sourceVisibleLines[index])?L"Enable source rule":L"Disable source rule");
  }else SetWindowTextW(GetDlgItem(hwnd,ID_RULE_TOGGLE),L"Enable / disable");
  EnableWindow(GetDlgItem(hwnd,ID_RULE_SOURCE_TOGGLE),g_app.sourceRulesAvailable);
  EnableWindow(GetDlgItem(hwnd,ID_RULE_SOURCE_PREVIOUS),g_app.includeSourceRules&&g_app.sourceRulesAvailable&&g_app.sourceRulePage>0);
  EnableWindow(GetDlgItem(hwnd,ID_RULE_SOURCE_NEXT),g_app.includeSourceRules&&g_app.sourceRulesAvailable&&g_app.sourceRulePage+1<g_app.sourceRulePageCount);
  wchar_t pageLabel[128];
  if(!g_app.sourceRulesAvailable)wcscpy_s(pageLabel,_countof(pageLabel),L"Source rules unavailable until applied");
  else _snwprintf_s(pageLabel,_countof(pageLabel),_TRUNCATE,L"Source rules: %s · %d/%d",g_app.includeSourceRules?L"Included":L"Hidden",g_app.sourceRulePage+1,g_app.sourceRulePageCount?g_app.sourceRulePageCount:1);
  SetWindowTextW(GetDlgItem(hwnd,ID_RULE_SOURCE_TOGGLE),pageLabel);
 }
 if(g_app.page==PAGE_SOURCES&&IsWindow(g_app.sourceList)){
  int selected=(int)SendMessageW(g_app.sourceList,LB_GETCURSEL,0,0);
  BOOL enabled=selected!=LB_ERR;
  EnableWindow(GetDlgItem(hwnd,ID_SAVE),enabled);
  EnableWindow(GetDlgItem(hwnd,ID_TOGGLE_SOURCE),enabled);
  EnableWindow(GetDlgItem(hwnd,ID_SOURCE_TYPE),enabled);
  EnableWindow(GetDlgItem(hwnd,ID_SOURCE_LOCATION_TYPE),enabled);
  EnableWindow(GetDlgItem(hwnd,ID_SOURCE_BROWSE),enabled&&g_app.selectedSource>=0&&g_app.selectedSource<g_app.settings.sourceCount&&g_app.settings.sources[g_app.selectedSource].localFile);
  EnableWindow(GetDlgItem(hwnd,ID_SOURCE_DELETE),enabled);
 }
}
typedef struct WorkerData {ApplyResult result;Settings settings;RuleSet blocked,allowed,redirected,sourceBlocked,sourceAllowed,sourceRedirected;HWND owner;BOOL restore;BOOL check;BOOL sourceCacheSaved;} WorkerData;
static BOOL SetDailyTask(HWND hwnd,BOOL enable)
{
 wchar_t exe[MAX_PATH],args[1024];DWORD n=GetModuleFileNameW(NULL,exe,MAX_PATH);
 if(!n||n>=MAX_PATH)return FALSE;
 if(enable)_snwprintf_s(args,_countof(args),_TRUNCATE,L"/Create /F /SC DAILY /ST 12:00 /RL HIGHEST /TN \"AdAway Windows Update\" /TR \"\\\"%s\\\" --silent-update --settings-dir \\\"%s\\\"\"",exe,g_app.settings.appData);
 else wcsncpy_s(args,_countof(args),L"/Delete /F /TN \"AdAway Windows Update\"",_TRUNCATE);
 SHELLEXECUTEINFOW info={0};info.cbSize=sizeof(info);info.fMask=SEE_MASK_NOCLOSEPROCESS;info.hwnd=hwnd;
 info.lpVerb=L"runas";info.lpFile=L"schtasks.exe";info.lpParameters=args;info.nShow=SW_HIDE;
 if(!ShellExecuteExW(&info)||!info.hProcess)return FALSE;
 WaitForSingleObject(info.hProcess,30000);DWORD code=1;GetExitCodeProcess(info.hProcess,&code);CloseHandle(info.hProcess);
 return code==0;
}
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
static void PostProgress(const wchar_t *text)
{
 wchar_t *copy=_wcsdup(text);
 if(copy&&!PostMessageW(g_app.window,WM_APP_PROGRESS,0,(LPARAM)copy))free(copy);
}
static void MergeSourceMetadata(Settings *target,const Settings *worker)
{
 for(int i=0;i<worker->sourceCount&&i<target->sourceCount;i++){
  HostSource *to=&target->sources[i];const HostSource *from=&worker->sources[i];
  if(to->localFile!=from->localFile||wcscmp(to->url,from->url)!=0)continue;
  to->localModified=from->localModified;to->onlineModified=from->onlineModified;to->ruleCount=from->ruleCount;
  wcsncpy_s(to->entityTag,_countof(to->entityTag),from->entityTag,_TRUNCATE);
 }
}
static void FreeWorkerData(WorkerData *d)
{
 RuleSet_Free(&d->blocked);RuleSet_Free(&d->allowed);RuleSet_Free(&d->redirected);
 RuleSet_Free(&d->sourceBlocked);RuleSet_Free(&d->sourceAllowed);RuleSet_Free(&d->sourceRedirected);free(d);
}
static DWORD WINAPI ApplyWorker(void *arg)
{
 WorkerData *d=(WorkerData*)arg;
 if(d->restore){
  d->result.success=Hosts_Restore(&d->settings);
  if(!d->result.success)wcscpy_s(d->result.message,512,L"Could not restore the saved hosts file. Check administrator access and file permissions.");
 }else if(d->check){
  d->result.success=Blocklist_CheckSources(&d->settings,&d->result);
 }else{
  RuleSet_Init(&d->blocked);RuleSet_Init(&d->allowed);RuleSet_Init(&d->redirected);
  RuleSet_Init(&d->sourceBlocked);RuleSet_Init(&d->sourceAllowed);RuleSet_Init(&d->sourceRedirected);
  if(Blocklist_Build(&d->settings,&d->blocked,&d->allowed,&d->redirected,&d->sourceBlocked,&d->sourceAllowed,&d->sourceRedirected,&d->result)){
   if(!Hosts_Apply(&d->settings,&d->blocked,&d->allowed,&d->redirected)){
    d->result.success=FALSE;
    wcscpy_s(d->result.message,512,L"Could not safely update the Windows hosts file. Check administrator access and file permissions.");
   }else {d->result.success=TRUE;d->sourceCacheSaved=Blocklist_SaveSourceRules(&d->settings,&d->sourceBlocked,&d->sourceAllowed,&d->sourceRedirected);}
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
 g_app.busy=TRUE;g_app.progress[0]=L'\0';wcscpy_s(g_app.status,256,restore?L"Reverting to default hosts file":L"Retrieving sources");Blocklist_SetProgress(PostProgress);InvalidateRect(hwnd,NULL,TRUE);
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
 for(int i=0;i<g_app.settings.sourceCount;i++){
  HostSource *source=&g_app.settings.sources[i];
  DWORD attributes=source->localFile?GetFileAttributesW(source->url):INVALID_FILE_ATTRIBUTES;
  BOOL invalidLocation=source->localFile?(attributes==INVALID_FILE_ATTRIBUTES||(attributes&FILE_ATTRIBUTE_DIRECTORY)):
   (_wcsnicmp(source->url,L"https://",8)!=0||!source->url[8]);
  if(source->enabled&&(!source->name[0]||invalidLocation)){
   MessageBoxW(hwnd,source->localFile?L"One of the enabled sources has no readable local file. Select an existing hosts file first.":L"One of the enabled sources is incomplete. Finish its name and HTTPS URL before updating.",APP_TITLE,MB_ICONWARNING);
   g_app.selectedSource=i;UI_SetPage(hwnd,PAGE_SOURCES);return;
  }
 }
 StartHostsOperation(hwnd,FALSE);
}
void UI_StartRestore(HWND hwnd){StartHostsOperation(hwnd,TRUE);}
static void UI_StartSourceCheck(HWND hwnd)
{
 if(g_app.busy)return;
 SaveEdits();
 WorkerData*d=(WorkerData*)calloc(1,sizeof(*d));
 if(!d){wcscpy_s(g_app.status,256,L"Not enough memory to check sources.");InvalidateRect(hwnd,NULL,TRUE);return;}
 memcpy(&d->settings,&g_app.settings,sizeof(d->settings));d->owner=hwnd;d->check=TRUE;
 g_app.busy=TRUE;g_app.progress[0]=L'\0';wcscpy_s(g_app.status,256,L"Checking for update");Blocklist_SetProgress(PostProgress);InvalidateRect(hwnd,NULL,TRUE);
 HANDLE thread=CreateThread(NULL,0,ApplyWorker,d,0,NULL);
 if(thread)CloseHandle(thread);
 else{FreeWorkerData(d);g_app.busy=FALSE;wcscpy_s(g_app.status,256,L"Windows could not start the source check.");InvalidateRect(hwnd,NULL,TRUE);}
}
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

 Text(dc,logicalW-58,18,L"6.1.4",14,HDR2,FALSE);
 int brandY=(int)(g.header*.30),maxBrandY=g.statY-92;
 if(brandY>maxBrandY)brandY=maxBrandY;
 if(brandY<0)brandY=0;
 if(g_app.logo)DrawIconAt(dc,g.margin+18,brandY,g_app.logo,76);
 Text(dc,g.margin+116,brandY+3,L"AdAway",27,FG,FALSE);
 Text(dc,g.margin+116,brandY+38,L"Open Source ad blocker",20,HDR2,FALSE);

 const wchar_t *labels[]={L"Blocked",L"Allowed",L"Redirected"};
 const size_t values[]={g_app.blockedCount,g_app.allowedCount,g_app.redirectedCount};
 const HomeIcon badgeIcons[]={HOME_ICON_BLOCKED,HOME_ICON_ALLOWED,HOME_ICON_REDIRECTED};
 for(int i=0;i<3;i++){
  int x=g.margin+i*(g.tileW+g.gap),cx=x+g.tileW/2;
  Card(dc,x,g.statY,g.tileW,g.statH);
  FillCircle(dc,cx,g.statY,21,CARD);
  DrawIconCentered(dc,ThemeIcon(badgeIcons[i]),cx,g.statY,32);
  wchar_t value[32];_snwprintf_s(value,32,_TRUNCATE,L"%zu",values[i]);
  CenterText(dc,x,g.statY+30,g.tileW,value,29,FG,TRUE);
  CenterText(dc,x,g.statY+67,g.tileW,labels[i],19,MUTED,FALSE);
 }

 int sx=g.margin,sw=logicalW-2*g.margin,sy=g.sourceY,sh=g.sourceH;
 Card(dc,sx,sy,sw,sh);
 DrawIconAt(dc,sx+48,sy+40,ThemeIcon(HOME_ICON_BOOKMARK),48);
 int textX=sx+119,textW=sw-190,upToDate=0,outdatedCount=0;
 wchar_t current[100],outdated[100];
 Blocklist_CountSources(&g_app.settings,&upToDate,&outdatedCount);
 /* Same wording as the up_to_date_source_label and outdated_source_label plurals of the Android app. */
 _snwprintf_s(current,100,_TRUNCATE,L"%d up-to-date source%s",upToDate,upToDate==1?L"":L"s");
 _snwprintf_s(outdated,100,_TRUNCATE,L"%d outdated source%s",outdatedCount,outdatedCount==1?L"":L"s");
 CenterText(dc,textX,sy+31,textW,current,18,MUTED,FALSE);
 CenterText(dc,textX,sy+81,textW,outdated,18,MUTED,FALSE);
 DrawIconAt(dc,sx+sw-48,sy+16,ThemeIcon(HOME_ICON_SYNC),32);
 DrawIconAt(dc,sx+sw-48,sy+64,ThemeIcon(HOME_ICON_DOWNLOAD),32);
 if(g_app.busy||g_app.configurationDirty||g_app.status[0]){
  const wchar_t *message=g_app.busy?(g_app.progress[0]?g_app.progress:L"Retrieving sources"):g_app.configurationDirty?L"Changes pending — download and apply":g_app.status;
  CenterText(dc,textX,sy+sh-20,textW,message,13,PALE,FALSE);
 }

 const wchar_t *firstLine[]={L"Show DNS request",L"Show help",L"Support the"};
 const wchar_t *secondLine[]={L"log",L"and tips",L"project"};
 const HomeIcon tileIcons[]={HOME_ICON_LOG,HOME_ICON_HELP,HOME_ICON_FAVORITE};
 for(int i=0;i<3;i++){
  int x=g.margin+i*(g.tileW+g.gap),cx=x+g.tileW/2;
  Card(dc,x,g.tileCardY,g.tileW,g.tileH);
  FillCircle(dc,cx,g.tileCardY,21,CARD);
  DrawIconCentered(dc,ThemeIcon(tileIcons[i]),cx,g.tileCardY,32);
  CenterText(dc,x,g.tileCardY+34,g.tileW,firstLine[i],15,MUTED,FALSE);
  CenterText(dc,x,g.tileCardY+54,g.tileW,secondLine[i],15,MUTED,FALSE);
 }

 RECT bar={0,UI_Scale(g.barY),w,h};HBRUSH barBrush=CreateSolidBrush(BAR);
 FillRect(dc,&bar,barBrush);DeleteObject(barBrush);
 DrawIconAt(dc,g.margin,g.barY+20,ThemeIcon(HOME_ICON_MENU),24);
 DrawIconAt(dc,logicalW-g.margin-72,g.barY+20,ThemeIcon(HOME_ICON_SYNC),24);
 DrawIconAt(dc,logicalW-g.margin-36,g.barY+20,ThemeIcon(HOME_ICON_PLAYLIST_ADD),24);

 int centerX=logicalW/2,centerY=g.barY-16;
 FillCircle(dc,centerX,centerY+7,37,SHADOW);
 FillCircle(dc,centerX,centerY,34,RED);
 if(g_app.protectionOn)
  DrawIconCentered(dc,ThemeIcon(HOME_ICON_PAUSE),centerX,centerY,24);
 else
  CenterText(dc,centerX-18,centerY-14,36,L"▶",22,HDR,TRUE);

 if(g_app.drawerOpen){
  RECT drawer={0,UI_Scale(g.barY-154),w,UI_Scale(g.barY)};HBRUSH drawerBrush=CreateSolidBrush(BAR);
  FillRect(dc,&drawer,drawerBrush);DeleteObject(drawerBrush);
  DrawIconAt(dc,24,g.barY-146,ThemeIcon(HOME_ICON_GITHUB),24);
  Text(dc,60,g.barY-144,L"GitHub project",18,FG,FALSE);
  DrawIconAt(dc,24,g.barY-92,ThemeIcon(HOME_ICON_SETTINGS),24);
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
 Text(dc,96,44,L"AdAway",29,HDR,FALSE);
 Text(dc,98,82,L"Open Source ad blocker",17,HDR2,FALSE);
 Text(dc,w-58,18,L"6.1.4",14,HDR2,FALSE);
 CenterText(dc,0,g.headerY+8,w,L"Welcome to AdAway!",21,FG,TRUE);
 CenterText(dc,0,g.headerY+34,w,L"AdAway provides two ad blocking methods. Pick the one you like:",14,MUTED,FALSE);

 int left=g.margin,right=g.margin+g.cardW+g.gap;
 Card(dc,left,g.cardY,g.cardW,g.cardH);
 DrawIconCentered(dc,ThemeIcon(HOME_ICON_SETTINGS),left+g.cardW/2,g.cardY+54,38);
 CenterText(dc,left+12,g.cardY+84,g.cardW-24,L"Hosts file",22,FG,TRUE);
 CenterText(dc,left+12,g.cardY+110,g.cardW-24,L"ad blocking",22,FG,TRUE);
 CenterText(dc,left+20,g.cardY+160,g.cardW-40,L"Faster",16,MUTED,FALSE);
 CenterText(dc,left+20,g.cardY+188,g.cardW-40,L"Battery friendly",16,MUTED,FALSE);
 CenterText(dc,left+20,g.cardY+216,g.cardW-40,L"Administrator required",16,MUTED,FALSE);
 CardColor(dc,right,g.cardY,g.cardW,g.cardH,CARD2);
 DrawIconCentered(dc,ThemeIcon(HOME_ICON_HELP),right+g.cardW/2,g.cardY+54,38);
 CenterText(dc,right+12,g.cardY+84,g.cardW-24,L"VPN based",22,PALE,TRUE);
 CenterText(dc,right+12,g.cardY+110,g.cardW-24,L"ad blocking",22,PALE,TRUE);
 CenterText(dc,right+20,g.cardY+160,g.cardW-40,L"Slower",16,MUTED,FALSE);
 CenterText(dc,right+20,g.cardY+188,g.cardW-40,L"Run in background",16,MUTED,FALSE);
 CenterText(dc,right+20,g.cardY+216,g.cardW-40,L"Not available on Windows",16,MUTED,FALSE);
 CenterText(dc,0,g.cardY+g.cardH+18,w,L"You can reopen this choice later in Preferences.",14,MUTED,FALSE);
}
static void ChooseHostsMethod(HWND hwnd)
{
 g_app.settings.method=METHOD_HOSTS;Settings_Save(&g_app.settings);
 if(g_app.wizard){UI_SetPage(hwnd,PAGE_SYNC);UI_StartApply(hwnd);}
 else UI_SetPage(hwnd,PAGE_HOME);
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
  else if(x>width-104){if(x>width-52)UI_SetPage(hwnd,PAGE_SOURCES);else UI_StartApply(hwnd);}
  return;
 }
 if(g_app.drawerOpen&&y>=g.barY-154){if(y<g.barY-96)ShellExecuteW(hwnd,L"open",L"https://github.com/AdAway/AdAway",NULL,NULL,SW_SHOWNORMAL);else UI_SetPage(hwnd,PAGE_PREFERENCES);g_app.drawerOpen=FALSE;return;}
 if(y>=g.statY&&y<=g.statY+g.statH+18){
  int relative=x-g.margin;if(relative<0)return;int index=relative/(g.tileW+g.gap);
  if(index>=0&&index<3&&relative%(g.tileW+g.gap)<g.tileW){g_app.selectedRuleType=index;UI_SetPage(hwnd,PAGE_RULES);}return;
 }
 if(y>=g.sourceY&&y<=g.sourceY+g.sourceH){
  if(x>width-72){if(y<g.sourceY+58)UI_StartSourceCheck(hwnd);else UI_StartApply(hwnd);}
  else UI_SetPage(hwnd,PAGE_SOURCES);return;
 }
 if(y>=g.tileCardY-22&&y<=g.tileCardY+g.tileH+16){
  if(x<g.margin+g.tileW)UI_SetPage(hwnd,PAGE_LOG);
  else if(x<g.margin+2*(g.tileW+g.gap)){g_app.helpTab=0;UI_SetPage(hwnd,PAGE_HELP);}
  else UI_SetPage(hwnd,PAGE_SUPPORT);
 }
}
static void SaveEdits(void)
{
 if(g_app.page==PAGE_SOURCES&&g_app.selectedSource>=0&&g_app.selectedSource<g_app.settings.sourceCount){
  HostSource*s=&g_app.settings.sources[g_app.selectedSource];
  wchar_t oldName[MAX_SOURCE_NAME],oldUrl[MAX_SOURCE_URL];
  wcsncpy_s(oldName,MAX_SOURCE_NAME,s->name,_TRUNCATE);wcsncpy_s(oldUrl,MAX_SOURCE_URL,s->url,_TRUNCATE);
  BOOL oldLocalFile=s->localFile;
  if(IsWindow(g_app.sourceNameEdit))GetWindowTextW(g_app.sourceNameEdit,s->name,MAX_SOURCE_NAME);
  if(IsWindow(g_app.sourceUrlEdit))GetWindowTextW(g_app.sourceUrlEdit,s->url,MAX_SOURCE_URL);
  if(wcscmp(oldName,s->name)!=0||wcscmp(oldUrl,s->url)!=0||oldLocalFile!=s->localFile){g_app.configurationDirty=TRUE;g_app.settings.configurationDirty=TRUE;}
 }
 if(g_app.page==PAGE_RULES){
  Settings_SaveRuleFiles(&g_app.settings);
 }
 if(g_app.page==PAGE_PREFERENCES&&IsWindow(g_app.prefRedirect4)&&IsWindow(g_app.prefRedirect6)){
  wchar_t ipv4[IP_CAP],ipv6[IP_CAP];IN_ADDR a4;IN6_ADDR a6;
  GetWindowTextW(g_app.prefRedirect4,ipv4,IP_CAP);TrimRule(ipv4);
  GetWindowTextW(g_app.prefRedirect6,ipv6,IP_CAP);TrimRule(ipv6);
  if(InetPtonW(AF_INET,ipv4,&a4)==1&&wcscmp(ipv4,g_app.settings.redirectIpv4)!=0){wcsncpy_s(g_app.settings.redirectIpv4,IP_CAP,ipv4,_TRUNCATE);g_app.configurationDirty=TRUE;}
  if(InetPtonW(AF_INET6,ipv6,&a6)==1&&wcscmp(ipv6,g_app.settings.redirectIpv6)!=0){wcsncpy_s(g_app.settings.redirectIpv6,IP_CAP,ipv6,_TRUNCATE);g_app.configurationDirty=TRUE;}
 }
 g_app.settings.configurationDirty=g_app.configurationDirty;
 Settings_Save(&g_app.settings);
}
static BOOL SourceEditorValid(HWND hwnd)
{
 if(g_app.selectedSource<0||g_app.selectedSource>=g_app.settings.sourceCount)return FALSE;
 SaveEdits();HostSource*s=&g_app.settings.sources[g_app.selectedSource];
 if(!s->name[0]){MessageBoxW(hwnd,L"Enter a name for this source.",APP_TITLE,MB_ICONWARNING);SetFocus(g_app.sourceNameEdit);return FALSE;}
 if(s->localFile){
  DWORD attributes=GetFileAttributesW(s->url);
  if(!s->url[0]||attributes==INVALID_FILE_ATTRIBUTES||(attributes&FILE_ATTRIBUTE_DIRECTORY)){
   MessageBoxW(hwnd,L"Choose an existing local hosts file.",APP_TITLE,MB_ICONWARNING);SetFocus(g_app.sourceUrlEdit);return FALSE;
  }
 }else if(_wcsnicmp(s->url,L"https://",8)!=0||s->url[8]==L'\0'){
  MessageBoxW(hwnd,L"Enter a complete HTTPS URL for this source.",APP_TITLE,MB_ICONWARNING);SetFocus(g_app.sourceUrlEdit);return FALSE;
 }
 return TRUE;
}
static void DrawOwnerButton(const DRAWITEMSTRUCT *item)
{
 RECT r=item->rcItem;int id=GetDlgCtrlID(item->hwndItem);
 BOOL selected=(id==ID_RULE_BLOCKED&&g_app.selectedRuleType==0)||(id==ID_RULE_ALLOWED&&g_app.selectedRuleType==1)||(id==ID_RULE_REDIRECTED&&g_app.selectedRuleType==2)||
  (id==ID_HELP_FAQ&&g_app.helpTab==0)||(id==ID_HELP_PROBLEMS&&g_app.helpTab==1)||(id==ID_HELP_WINDOWS&&g_app.helpTab==2);
 COLORREF color=(id==ID_CHOOSE_METHOD||selected)?RED:CARD;
 if(item->itemState&ODS_DISABLED)color=BTN_OFF;
 else if(item->itemState&ODS_SELECTED)color=RGB(140,24,24);
 else if(item->itemState&ODS_HOTLIGHT)color=(id==ID_CHOOSE_METHOD||selected)?RGB(205,40,40):BTN_HOT;
 HBRUSH brush=CreateSolidBrush(color);HPEN pen=CreatePen(PS_NULL,0,color);
 HGDIOBJ oldBrush=SelectObject(item->hDC,brush),oldPen=SelectObject(item->hDC,pen);
 RoundRect(item->hDC,r.left+1,r.top+1,r.right-1,r.bottom-1,UI_Scale(10),UI_Scale(10));
 SelectObject(item->hDC,oldBrush);SelectObject(item->hDC,oldPen);DeleteObject(brush);DeleteObject(pen);
 wchar_t label[256];GetWindowTextW(item->hwndItem,label,256);
 HFONT font=(HFONT)SendMessageW(item->hwndItem,WM_GETFONT,0,0);HGDIOBJ oldFont=font?SelectObject(item->hDC,font):NULL;
 SetBkMode(item->hDC,TRANSPARENT);SetTextColor(item->hDC,(item->itemState&ODS_DISABLED)?MUTED:(((id==ID_CHOOSE_METHOD||selected)||(item->itemState&ODS_SELECTED))?HDR:FG));
 DrawTextW(item->hDC,label,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
 if(oldFont)SelectObject(item->hDC,oldFont);
 if(item->itemState&ODS_FOCUS){InflateRect(&r,-UI_Scale(5),-UI_Scale(5));DrawFocusRect(item->hDC,&r);}
}
LRESULT CALLBACK MainWndProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp)
{
 switch(msg){
  case WM_CREATE:
   g_uiDpi=QueryWindowDpi(hwnd);UpdateAppFont();g_app.page=g_app.settings.method==METHOD_UNSET?PAGE_SETUP:PAGE_HOME;g_app.wizard=g_app.settings.method==METHOD_UNSET;
   g_app.selectedSource=-1;g_app.window=hwnd;ApplyTheme(hwnd);Layout(hwnd);return 0;
  case WM_GETMINMAXINFO:{MINMAXINFO*mi=(MINMAXINFO*)lp;mi->ptMinTrackSize.x=UI_Scale(720);mi->ptMinTrackSize.y=UI_Scale(650);return 0;}
  case WM_DPICHANGED:{g_uiDpi=LOWORD(wp);UpdateAppFont();RECT*next=(RECT*)lp;SetWindowPos(hwnd,NULL,next->left,next->top,next->right-next->left,next->bottom-next->top,SWP_NOZORDER|SWP_NOACTIVATE);Layout(hwnd);InvalidateRect(hwnd,NULL,TRUE);return 0;}
  case WM_SETTINGCHANGE:if(g_app.settings.themeMode==0&&lp&&wcscmp((const wchar_t*)lp,L"ImmersiveColorSet")==0){ApplyTheme(hwnd);RedrawWindow(hwnd,NULL,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);}break;
  case WM_ERASEBKGND:return 1;
  case WM_SIZE:Layout(hwnd);InvalidateRect(hwnd,NULL,TRUE);return 0;
  case WM_CTLCOLOREDIT:
  case WM_CTLCOLORLISTBOX:{HDC dc=(HDC)wp;SetTextColor(dc,FG);SetBkColor(dc,EDITBG);return (LRESULT)(g_app.editBrush?g_app.editBrush:GetStockObject(DKGRAY_BRUSH));}
  case WM_DRAWITEM:{const DRAWITEMSTRUCT*item=(const DRAWITEMSTRUCT*)lp;if(item&&item->CtlType==ODT_BUTTON){DrawOwnerButton(item);return TRUE;}break;}
  case WM_PAINT:{
   PAINTSTRUCT ps;HDC dc=BeginPaint(hwnd,&ps);RECT r;GetClientRect(hwnd,&r);
   int width=UI_Unscale(r.right),height=UI_Unscale(r.bottom);
   if(g_app.page==PAGE_HOME)DrawHome(dc,r.right,r.bottom);
   else if(g_app.page==PAGE_SETUP)DrawSetup(dc,r.right,r.bottom);
   else if(g_app.page==PAGE_SYNC||g_app.page==PAGE_WELCOME_SUPPORT){
    HBRUSH wb=CreateSolidBrush(BG);FillRect(dc,&r,wb);DeleteObject(wb);
    if(g_app.page==PAGE_SYNC){
     BOOL failed=!g_app.busy&&!g_app.protectionOn;
     CenterText(dc,24,height/2-130,width-48,g_app.busy?L"Syncing":failed?L"Failed to sync":L"Synced!",30,FG,TRUE);
     CenterText(dc,24,height/2-80,width-48,L"AdAway downloads ad networks to block from online sources.",15,MUTED,FALSE);
     CenterText(dc,24,height/2-56,width-48,L"You can customize them later in the settings.",15,MUTED,FALSE);
     if(g_app.busy)CenterText(dc,24,height/2-10,width-48,g_app.progress[0]?g_app.progress:L"Retrieving sources",14,PALE,FALSE);
     else if(failed&&g_app.status[0])CenterText(dc,24,height/2-10,width-48,g_app.status,14,PALE,FALSE);
    }else{
     CenterText(dc,24,height/2-130,width-48,L"Support me!",30,FG,TRUE);
     CenterText(dc,24,height/2-80,width-48,L"AdAway is a free and open-source app that I develop on my free time.",15,MUTED,FALSE);
     CenterText(dc,24,height/2-56,width-48,L"If you enjoy it, feel free to show your support:",15,MUTED,FALSE);
    }
   }
   else{
    HBRUSH brush=CreateSolidBrush(BG);FillRect(dc,&r,brush);DeleteObject(brush);
    Text(dc,24,22,L"‹  AdAway",20,FG,TRUE);
    if(g_app.page==PAGE_SOURCES){
     int listH=height-430;if(listH<140)listH=140;if(listH>340)listH=340;int detailsY=132+listH+16;
     Text(dc,24,68,L"Hosts sources",22,FG,TRUE);Text(dc,24,102,L"Add a source with Add source, or select one to edit it.",14,MUTED,FALSE);
     Text(dc,24,detailsY,L"Label",13,MUTED,FALSE);Text(dc,24,detailsY+40,L"Location",13,MUTED,FALSE);
     Text(dc,24,detailsY+80,L"Type and list format",13,MUTED,FALSE);
    }else if(g_app.page==PAGE_RULES){
     int listH=height-466;if(listH<145)listH=145;int detailsY=210+listH+8;
     const wchar_t *titles[]={L"Blocked hosts",L"Allowed hosts",L"Redirected hosts"};
     const wchar_t *descriptions[]={L"Source rules and custom domains map to the redirection address.",L"Allowed domains override matching block rules.",L"Each entry maps an IP address to a hostname."};
     (void)titles;Text(dc,24,58,L"Your lists",22,FG,TRUE);
     Text(dc,24,88,descriptions[g_app.selectedRuleType],13,MUTED,FALSE);
     Text(dc,24,detailsY,L"Hostname",13,MUTED,FALSE);
     if(g_app.selectedRuleType==2)Text(dc,24+(width-48)/2+5,detailsY,L"Destination IP",13,MUTED,FALSE);
    }else if(IsPrefPage(g_app.page)){
     DrawPrefPage(dc,width,height);
    }else if(g_app.page==PAGE_HELP){
     const wchar_t *titles[]={L"Help and tips",L"Common problems",L"Windows edition"};
     Text(dc,24,68,titles[g_app.helpTab<0||g_app.helpTab>2?0:g_app.helpTab],22,FG,TRUE);
     Text(dc,24,88,L"Help follows AdAway's original FAQ structure, adapted to Windows.",13,MUTED,FALSE);
    }else if(g_app.page==PAGE_LOG){
     Text(dc,24,68,L"DNS request log",22,FG,TRUE);
     Text(dc,24,88,L"Windows hosts mode does not capture individual DNS requests.",13,MUTED,FALSE);
    }else if(g_app.page==PAGE_SUPPORT){
     Text(dc,24,68,L"Support",22,FG,TRUE);
     CenterText(dc,24,128,width-48,L"AdAway is open-source software. These official links support its maintainers.",15,MUTED,FALSE);
     CenterText(dc,24,184,width-48,L"Choose a support option below to open it in your browser.",14,MUTED,FALSE);
    }else{
     Text(dc,24,68,L"AdAway",22,FG,TRUE);
    }
   }
   EndPaint(hwnd,&ps);return 0;
  }
  case WM_LBUTTONUP:
   if(g_app.page==PAGE_HOME){HomeClick(hwnd,GET_X_LPARAM(lp),GET_Y_LPARAM(lp));return 0;}
   if(IsPrefPage(g_app.page)&&GET_Y_LPARAM(lp)>=UI_Scale(52)){int row=PrefHitTest(hwnd,GET_Y_LPARAM(lp));if(row)SendMessageW(hwnd,WM_COMMAND,MAKEWPARAM(row,BN_CLICKED),0);return 0;}
   if(g_app.page!=PAGE_SETUP&&g_app.page!=PAGE_SYNC&&g_app.page!=PAGE_WELCOME_SUPPORT&&GET_Y_LPARAM(lp)<UI_Scale(52)){UI_SetPage(hwnd,(g_app.page==PAGE_PREF_UPDATE||g_app.page==PAGE_PREF_HOSTS||g_app.page==PAGE_PREF_BACKUP)?PAGE_PREFERENCES:PAGE_HOME);return 0;}
   break;
  case WM_COMMAND:{
   int id=LOWORD(wp);
   if(g_app.page==PAGE_SETUP&&id!=ID_CHOOSE_METHOD&&id!=ID_VPN_METHOD)return 0;
   if(g_app.page==PAGE_RULES&&id==ID_RULE_BLOCKED){SaveEdits();g_app.selectedRuleType=0;g_app.sourceRulePage=0;ClearControls(hwnd);Layout(hwnd);InvalidateRect(hwnd,NULL,TRUE);return 0;}
   if(g_app.page==PAGE_RULES&&id==ID_RULE_ALLOWED){SaveEdits();g_app.selectedRuleType=1;g_app.sourceRulePage=0;ClearControls(hwnd);Layout(hwnd);InvalidateRect(hwnd,NULL,TRUE);return 0;}
   if(g_app.page==PAGE_RULES&&id==ID_RULE_REDIRECTED){SaveEdits();g_app.selectedRuleType=2;g_app.sourceRulePage=0;ClearControls(hwnd);Layout(hwnd);InvalidateRect(hwnd,NULL,TRUE);return 0;}
   if(g_app.page==PAGE_RULES&&id==ID_RULE_SOURCE_TOGGLE){g_app.includeSourceRules=!g_app.includeSourceRules;g_app.sourceRulePage=0;RebuildRuleList(hwnd);UI_UpdateControls(hwnd);InvalidateRect(hwnd,NULL,TRUE);return 0;}
   if(g_app.page==PAGE_RULES&&id==ID_RULE_SOURCE_PREVIOUS&&g_app.sourceRulePage>0){g_app.sourceRulePage--;RebuildRuleList(hwnd);UI_UpdateControls(hwnd);return 0;}
   if(g_app.page==PAGE_RULES&&id==ID_RULE_SOURCE_NEXT&&g_app.sourceRulePage+1<g_app.sourceRulePageCount){g_app.sourceRulePage++;RebuildRuleList(hwnd);UI_UpdateControls(hwnd);return 0;}
   if(g_app.page==PAGE_RULES&&id==ID_RULE_SEARCH&&HIWORD(wp)==EN_CHANGE){g_app.sourceRulePage=0;RebuildRuleList(hwnd);UI_UpdateControls(hwnd);return 0;}
   if(g_app.page==PAGE_RULES&&id==ID_RULE_LIST&&HIWORD(wp)==LBN_SELCHANGE){LoadSelectedRule(hwnd);return 0;}
   if(g_app.page==PAGE_RULES&&id==ID_RULE_ADD){size_t before=wcsnlen_s(CurrentRuleText(),MAX_RULE_TEXT);ReplaceSelectedRule(hwnd,0);if(wcsnlen_s(CurrentRuleText(),MAX_RULE_TEXT)>before&&g_ruleVisibleCount){SendMessageW(g_app.ruleList,LB_SETCURSEL,g_ruleVisibleCount-1,0);LoadSelectedRule(hwnd);UI_UpdateControls(hwnd);}return 0;}
   if(g_app.page==PAGE_RULES&&id==ID_RULE_SAVE){ReplaceSelectedRule(hwnd,1);return 0;}
   if(g_app.page==PAGE_RULES&&id==ID_RULE_DELETE){if(SendMessageW(g_app.ruleList,LB_GETCURSEL,0,0)==LB_ERR)return 0;if(MessageBoxW(hwnd,g_app.selectedSourceRule?L"Remove this source rule from the active configuration?":L"Delete the selected custom rule?",APP_TITLE,MB_YESNO|MB_ICONQUESTION)==IDYES)ReplaceSelectedRule(hwnd,2);return 0;}
   if(g_app.page==PAGE_RULES&&id==ID_RULE_TOGGLE){if(g_app.selectedSourceRule)ToggleSourceRule(hwnd);else ReplaceSelectedRule(hwnd,3);return 0;}
   if(g_app.page==PAGE_RULES&&id==ID_RULE_COPY){CopySelectedRule(hwnd);return 0;}
   if(g_app.page==PAGE_HELP&&id==ID_HELP_FAQ){g_app.helpTab=0;UpdatePageText();InvalidateRect(hwnd,NULL,TRUE);return 0;}
   if(g_app.page==PAGE_HELP&&id==ID_HELP_PROBLEMS){g_app.helpTab=1;UpdatePageText();InvalidateRect(hwnd,NULL,TRUE);return 0;}
   if(g_app.page==PAGE_HELP&&id==ID_HELP_WINDOWS){g_app.helpTab=2;UpdatePageText();InvalidateRect(hwnd,NULL,TRUE);return 0;}
   if(id==ID_SHOW_HELP){g_app.helpTab=0;UI_SetPage(hwnd,PAGE_HELP);return 0;}
   if(id==ID_SHOW_LOG){UI_SetPage(hwnd,PAGE_LOG);return 0;}
   if(id==ID_SHOW_SUPPORT){UI_SetPage(hwnd,PAGE_SUPPORT);return 0;}
   if(id==ID_PREF_THEME){
    g_app.settings.themeMode=(g_app.settings.themeMode+1)%3;Settings_Save(&g_app.settings);ApplyTheme(hwnd);
    SetWindowTextW(GetDlgItem(hwnd,ID_PREF_THEME),g_app.settings.themeMode==1?L"Theme: Light":g_app.settings.themeMode==2?L"Theme: Dark":L"Theme: System");
    RedrawWindow(hwnd,NULL,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);return 0;}
   if(id==ID_PREF_DAILY){BOOL want=!g_app.settings.dailyUpdate;
    if(SetDailyTask(hwnd,want)){g_app.settings.dailyUpdate=want;Settings_Save(&g_app.settings);SetWindowTextW(GetDlgItem(hwnd,ID_PREF_DAILY),want?L"Daily update: On":L"Daily update: Off");}
    else MessageBoxW(hwnd,L"Could not change the scheduled task. Approve the administrator prompt and try again.",APP_TITLE,MB_ICONWARNING);
    InvalidateRect(hwnd,NULL,TRUE);return 0;}
   if(id==ID_PREF_IPV6){g_app.settings.enableIpv6=!g_app.settings.enableIpv6;g_app.configurationDirty=TRUE;g_app.settings.configurationDirty=TRUE;Settings_Save(&g_app.settings);SetWindowTextW(GetDlgItem(hwnd,ID_PREF_IPV6),g_app.settings.enableIpv6?L"IPv6 entries: On":L"IPv6 entries: Off");InvalidateRect(hwnd,NULL,TRUE);return 0;}
   if(id==ID_UPDATE_ON_START){g_app.settings.checkSourcesOnStart=!g_app.settings.checkSourcesOnStart;Settings_Save(&g_app.settings);SetWindowTextW(GetDlgItem(hwnd,ID_UPDATE_ON_START),g_app.settings.checkSourcesOnStart?L"Check on start: On":L"Check on start: Off");InvalidateRect(hwnd,NULL,TRUE);return 0;}
   if(id==ID_BACKUP_EXPORT){wchar_t message[256]=L"";if(Backup_Export(hwnd,&g_app.settings,message,_countof(message))&&message[0])MessageBoxW(hwnd,message,APP_TITLE,MB_ICONINFORMATION);else if(message[0])MessageBoxW(hwnd,message,APP_TITLE,MB_ICONWARNING);return 0;}
   if(id==ID_BACKUP_IMPORT){wchar_t message[256]=L"";if(Backup_Import(hwnd,&g_app.settings,message,_countof(message))){wchar_t hostsPath[MAX_PATH];if(Hosts_GetPath(hostsPath,MAX_PATH))g_app.protectionOn=Hosts_IsActive(hostsPath);if(g_app.protectionOn){g_app.blockedCount=g_app.settings.savedBlockedCount;g_app.allowedCount=g_app.settings.savedAllowedCount;g_app.redirectedCount=g_app.settings.savedRedirectedCount;}else g_app.blockedCount=g_app.allowedCount=g_app.redirectedCount=0;g_app.updatedSources=0;g_app.sourceCheckOnly=FALSE;g_app.configurationDirty=TRUE;g_app.settings.configurationDirty=TRUE;Settings_Save(&g_app.settings);MessageBoxW(hwnd,message,APP_TITLE,MB_ICONINFORMATION);InvalidateRect(hwnd,NULL,TRUE);}else if(message[0])MessageBoxW(hwnd,message,APP_TITLE,MB_ICONWARNING);return 0;}
   if(id==ID_OPEN_HOSTS){wchar_t hostsPath[MAX_PATH],parameters[MAX_PATH+8];if(Hosts_GetPath(hostsPath,MAX_PATH)){_snwprintf_s(parameters,_countof(parameters),_TRUNCATE,L"\"%s\"",hostsPath);HINSTANCE result=ShellExecuteW(hwnd,L"runas",L"notepad.exe",parameters,NULL,SW_SHOWNORMAL);if((INT_PTR)result<=32)MessageBoxW(hwnd,L"Could not open the Windows hosts file.",APP_TITLE,MB_ICONWARNING);}return 0;}
   if(id==ID_LOG_REFRESH){HINSTANCE result=ShellExecuteW(hwnd,L"open",L"cmd.exe",L"/k ipconfig.exe /displaydns",NULL,SW_SHOWNORMAL);if((INT_PTR)result<=32)MessageBoxW(hwnd,L"Could not open the Windows DNS cache view.",APP_TITLE,MB_ICONWARNING);return 0;}
   if(id==ID_SUPPORT_PAYPAL){ShellExecuteW(hwnd,L"open",L"https://paypal.me/BruceBUJON",NULL,NULL,SW_SHOWNORMAL);return 0;}
   if(id==ID_SUPPORT_SPONSOR){ShellExecuteW(hwnd,L"open",L"https://github.com/sponsors/PerfectSlayer",NULL,NULL,SW_SHOWNORMAL);return 0;}
   if(id==ID_HOME){UI_SetPage(hwnd,(g_app.page==PAGE_PREF_UPDATE||g_app.page==PAGE_PREF_HOSTS||g_app.page==PAGE_PREF_BACKUP)?PAGE_PREFERENCES:PAGE_HOME);return 0;}
   if(id==ID_WELCOME_BACK){UI_SetPage(hwnd,g_app.page==PAGE_SYNC?PAGE_SETUP:PAGE_SYNC);return 0;}
   if(id==ID_WELCOME_NEXT){if(g_app.page==PAGE_SYNC)UI_SetPage(hwnd,PAGE_WELCOME_SUPPORT);else{g_app.wizard=FALSE;UI_SetPage(hwnd,PAGE_HOME);}return 0;}
   if(id==ID_WELCOME_RETRY){UI_StartApply(hwnd);Layout(hwnd);return 0;}
   if(id==ID_PREF_GO_UPDATE){UI_SetPage(hwnd,PAGE_PREF_UPDATE);return 0;}
   if(id==ID_PREF_GO_HOSTS){UI_SetPage(hwnd,PAGE_PREF_HOSTS);return 0;}
   if(id==ID_PREF_GO_BACKUP){UI_SetPage(hwnd,PAGE_PREF_BACKUP);return 0;}
   if(id==ID_PREF_SYNC){g_app.settings.syncOnUpdate=!g_app.settings.syncOnUpdate;Settings_Save(&g_app.settings);InvalidateRect(hwnd,NULL,TRUE);return 0;}
   if(id==ID_PREF_EDIT4||id==ID_PREF_EDIT6){
    BOOL v6=id==ID_PREF_EDIT6;wchar_t value[IP_CAP];IN_ADDR a4;IN6_ADDR a6;
    wcsncpy_s(value,IP_CAP,v6?g_app.settings.redirectIpv6:g_app.settings.redirectIpv4,_TRUNCATE);
    if(PromptText(hwnd,v6?L"Configure IPv6 redirection":L"Configure IPv4 redirection",v6?L"IPv6 address where blocked hosts are redirected:":L"IPv4 address where blocked hosts are redirected:",value,IP_CAP)){
     TrimRule(value);
     if(InetPtonW(v6?AF_INET6:AF_INET,value,v6?(void*)&a6:(void*)&a4)==1){
      wcsncpy_s(v6?g_app.settings.redirectIpv6:g_app.settings.redirectIpv4,IP_CAP,value,_TRUNCATE);
      g_app.configurationDirty=TRUE;g_app.settings.configurationDirty=TRUE;Settings_Save(&g_app.settings);
     }else MessageBoxW(hwnd,v6?L"This is not a valid IPv6 address.":L"This is not a valid IPv4 address.",APP_TITLE,MB_ICONWARNING);
    }
    InvalidateRect(hwnd,NULL,TRUE);return 0;
   }
   if(id==ID_SOURCES){UI_SetPage(hwnd,PAGE_SOURCES);return 0;}
   if(id==ID_RULES){UI_SetPage(hwnd,PAGE_RULES);return 0;}
   if(id==ID_PREFERENCES){UI_SetPage(hwnd,PAGE_PREFERENCES);return 0;}
   if(id==ID_APPLY){SaveEdits();UI_StartApply(hwnd);return 0;}
   if(id==ID_CHOOSE_METHOD){if(g_app.page==PAGE_SETUP)ChooseHostsMethod(hwnd);else UI_SetPage(hwnd,PAGE_SETUP);return 0;}
   if(id==ID_VPN_METHOD){ExplainVpnUnavailable(hwnd);return 0;}
   if(id==ID_RESTORE){UI_StartRestore(hwnd);return 0;}
   if(id==ID_SAVE){if(g_app.page==PAGE_SOURCES&&!SourceEditorValid(hwnd))return 0;SaveEdits();wcscpy_s(g_app.status,256,L"Changes saved.");InvalidateRect(hwnd,NULL,TRUE);return 0;}
   if(id==ID_ADD){
    SaveEdits();
    if(g_app.settings.sourceCount<MAX_SOURCES){int i=g_app.settings.sourceCount++;HostSource*s=&g_app.settings.sources[i];
     ZeroMemory(s,sizeof(*s));wcscpy_s(s->name,MAX_SOURCE_NAME,L"New hosts source");wcscpy_s(s->url,MAX_SOURCE_URL,L"https://");s->enabled=TRUE;g_app.selectedSource=i;
     g_app.configurationDirty=TRUE;g_app.settings.configurationDirty=TRUE;Settings_Save(&g_app.settings);ClearControls(hwnd);Layout(hwnd);InvalidateRect(hwnd,NULL,TRUE);
    }else MessageBoxW(hwnd,L"The maximum of 128 hosts sources has been reached.",APP_TITLE,MB_ICONINFORMATION);
    return 0;
   }
   if(id==ID_SOURCE_LOCATION_TYPE&&g_app.selectedSource>=0&&g_app.selectedSource<g_app.settings.sourceCount){
    SaveEdits();HostSource*s=&g_app.settings.sources[g_app.selectedSource];s->localFile=!s->localFile;
    wcsncpy_s(s->url,MAX_SOURCE_URL,s->localFile?L"":L"https://",_TRUNCATE);
    g_app.configurationDirty=TRUE;g_app.settings.configurationDirty=TRUE;Settings_Save(&g_app.settings);
    ClearControls(hwnd);Layout(hwnd);InvalidateRect(hwnd,NULL,TRUE);return 0;
   }
   if(id==ID_SOURCE_BROWSE&&g_app.selectedSource>=0&&g_app.selectedSource<g_app.settings.sourceCount){
    HostSource*s=&g_app.settings.sources[g_app.selectedSource];
    SaveEdits();wchar_t path[MAX_SOURCE_URL];wcsncpy_s(path,MAX_SOURCE_URL,s->url,_TRUNCATE);
    OPENFILENAMEW dialog={0};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=hwnd;
    dialog.lpstrFilter=L"Hosts and text files (*.txt;*.hosts;*.list)\0*.txt;*.hosts;*.list\0All files (*.*)\0*.*\0\0";
    dialog.lpstrFile=path;dialog.nMaxFile=MAX_SOURCE_URL;dialog.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
    if(GetOpenFileNameW(&dialog)){SetWindowTextW(g_app.sourceUrlEdit,path);SaveEdits();}
    else if(CommDlgExtendedError())MessageBoxW(hwnd,L"Could not open the local hosts file picker.",APP_TITLE,MB_ICONWARNING);
    return 0;
   }
   if(id==ID_SOURCE_TYPE&&g_app.selectedSource>=0&&g_app.selectedSource<g_app.settings.sourceCount){
    SaveEdits();HostSource*s=&g_app.settings.sources[g_app.selectedSource];
    s->allowList=!s->allowList;if(s->allowList)s->redirectList=FALSE;
    g_app.configurationDirty=TRUE;g_app.settings.configurationDirty=TRUE;Settings_Save(&g_app.settings);ClearControls(hwnd);Layout(hwnd);InvalidateRect(hwnd,NULL,TRUE);return 0;
   }
   if(id==ID_SOURCE_REDIRECT&&g_app.selectedSource>=0&&g_app.selectedSource<g_app.settings.sourceCount){
    SaveEdits();HostSource*s=&g_app.settings.sources[g_app.selectedSource];
    if(s->allowList){MessageBoxW(hwnd,L"Redirected hosts only apply to block lists.",APP_TITLE,MB_ICONINFORMATION);return 0;}
    if(!s->redirectList&&MessageBoxW(hwnd,L"Allowing redirected hosts may cause security issues. Only use this settings on a trusted source as it could redirect some sensitive traffic to whatever server it wants.\n\nApply redirected hosts?",APP_TITLE,MB_YESNO|MB_ICONWARNING)!=IDYES)return 0;
    s->redirectList=!s->redirectList;
    g_app.configurationDirty=TRUE;g_app.settings.configurationDirty=TRUE;Settings_Save(&g_app.settings);ClearControls(hwnd);Layout(hwnd);InvalidateRect(hwnd,NULL,TRUE);return 0;
   }
   if(id==ID_SOURCE_DELETE){
    if(g_app.selectedSource<0||g_app.selectedSource>=g_app.settings.sourceCount){MessageBoxW(hwnd,L"Select a source to delete.",APP_TITLE,MB_ICONINFORMATION);return 0;}
    if(MessageBoxW(hwnd,L"Delete the selected hosts source?",APP_TITLE,MB_YESNO|MB_ICONQUESTION)!=IDYES)return 0;
    SaveEdits();memmove(&g_app.settings.sources[g_app.selectedSource],&g_app.settings.sources[g_app.selectedSource+1],(size_t)(g_app.settings.sourceCount-g_app.selectedSource-1)*sizeof(HostSource));
    g_app.settings.sourceCount--;g_app.selectedSource=-1;g_app.configurationDirty=TRUE;g_app.settings.configurationDirty=TRUE;Settings_Save(&g_app.settings);ClearControls(hwnd);Layout(hwnd);InvalidateRect(hwnd,NULL,TRUE);return 0;
   }
   if(id==ID_TOGGLE_SOURCE&&g_app.selectedSource>=0&&g_app.selectedSource<g_app.settings.sourceCount){
    SaveEdits();g_app.settings.sources[g_app.selectedSource].enabled=!g_app.settings.sources[g_app.selectedSource].enabled;g_app.configurationDirty=TRUE;g_app.settings.configurationDirty=TRUE;Settings_Save(&g_app.settings);
    ClearControls(hwnd);Layout(hwnd);InvalidateRect(hwnd,NULL,TRUE);return 0;
   }
   if(id==1&&HIWORD(wp)==LBN_SELCHANGE){
    SaveEdits();g_app.selectedSource=(int)SendMessageW(g_app.sourceList,LB_GETCURSEL,0,0);
    if(g_app.selectedSource>=0){HostSource*s=&g_app.settings.sources[g_app.selectedSource];SetWindowTextW(g_app.sourceNameEdit,s->name);SetWindowTextW(g_app.sourceUrlEdit,s->url);SetWindowTextW(GetDlgItem(hwnd,ID_SOURCE_TYPE),SourceTypeName(s));SetWindowTextW(GetDlgItem(hwnd,ID_SOURCE_LOCATION_TYPE),SourceLocationName(s));}
    UI_UpdateControls(hwnd);
    return 0;
   }
   break;
  }
  case WM_APP_PROGRESS:{wchar_t *text=(wchar_t*)lp;if(g_app.busy&&text){wcsncpy_s(g_app.progress,_countof(g_app.progress),text,_TRUNCATE);InvalidateRect(hwnd,NULL,FALSE);}free(text);return 0;}
  case WM_APP_DONE:{
   WorkerData*d=(WorkerData*)lp;g_app.busy=FALSE;
   if(d->result.success){
    if(d->restore){g_app.protectionOn=FALSE;g_app.sourceCheckOnly=FALSE;g_app.blockedCount=g_app.allowedCount=g_app.redirectedCount=0;g_app.settings.savedBlockedCount=g_app.settings.savedAllowedCount=g_app.settings.savedRedirectedCount=0;Settings_Save(&g_app.settings);g_app.updatedSources=0;wcscpy_s(g_app.status,256,L"Default hosts file restored");}
    else if(d->check){MergeSourceMetadata(&g_app.settings,&d->settings);Settings_Save(&g_app.settings);g_app.updatedSources=d->result.updatedSources;g_app.sourceCheckOnly=TRUE;wcsncpy_s(g_app.status,256,d->result.message,_TRUNCATE);}
    else{g_app.blockedCount=d->result.blockedCount;g_app.allowedCount=d->result.allowedCount;g_app.redirectedCount=d->result.redirectedCount;g_app.settings.savedBlockedCount=g_app.blockedCount;g_app.settings.savedAllowedCount=g_app.allowedCount;g_app.settings.savedRedirectedCount=g_app.redirectedCount;g_app.configurationDirty=FALSE;g_app.settings.configurationDirty=FALSE;MergeSourceMetadata(&g_app.settings,&d->settings);Settings_Save(&g_app.settings);g_app.updatedSources=d->result.updatedSources;g_app.protectionOn=TRUE;g_app.sourceCheckOnly=FALSE;g_app.sourceRulesAvailable=d->sourceCacheSaved;wcscpy_s(g_app.status,256,d->sourceCacheSaved?L"Hosts file successfully updated":L"Protection updated; the source list view could not be saved.");}
   }else{wcsncpy_s(g_app.status,256,d->result.message,_TRUNCATE);MessageBoxW(hwnd,d->result.message,APP_TITLE,MB_ICONWARNING);}
   FreeWorkerData(d);if(g_app.page==PAGE_SOURCES)SaveEdits();if(g_app.page==PAGE_RULES||g_app.page==PAGE_SOURCES||g_app.page==PAGE_SYNC){ClearControls(hwnd);Layout(hwnd);}InvalidateRect(hwnd,NULL,TRUE);return 0;
  }
  case WM_APP_STARTUP_CHECK:
   if(g_app.settings.method==METHOD_HOSTS&&g_app.settings.checkSourcesOnStart)UI_StartSourceCheck(hwnd);
   return 0;
  case WM_CLOSE:
   if(g_app.busy){MessageBoxW(hwnd,L"Please wait for the hosts-file operation to finish before closing AdAway.",APP_TITLE,MB_ICONINFORMATION);return 0;}
   SaveEdits();DestroyWindow(hwnd);return 0;
  case WM_DESTROY:
   Settings_Save(&g_app.settings);if(g_app.editBrush){DeleteObject(g_app.editBrush);g_app.editBrush=NULL;}
   g_app.window=NULL;PostQuitMessage(0);return 0;
 }
 return DefWindowProcW(hwnd,msg,wp,lp);
}
