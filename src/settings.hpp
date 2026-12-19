// MDeck Shift editable settings + Options menu state machine (shift only;
// core.hpp/render.hpp are identical shared copies and stay untouched).
// Pure logic, no SDK/file IO: main.cpp persists serialize_settings() to
// <NBT_DATA_DIR>/settings.txt (the app-private folder) and loads it back
// through parse_settings(). Speed raw is km/h (confirmed by Moe 2026-12-17,
// raw logged in main); mph is a display conversion of that raw value.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "core.hpp"  // DmeMode (kDmeAuto/kDmeTwin/kDmeSingle)
namespace mdeck {

enum Units { kKmh=0, kMph=1 };
// Top menu: SHIFT | LAUNCH | WARM-UP fixed at the
// top of the app, NOT part of the scroll. Touch a tab or tilt
// left/right to switch section. Inside SHIFT, wheel/tap/swipe cycle
// the FULL/GEAR/RPM sub-pages only; LAUNCH (sprint timer, splits/
// records) and WARM-UP (temps) never scroll-switch.
enum Section { kSectionShift=0, kSectionLaunch=1, kSectionWarmUp=2,
               kSectionCount=3 };
enum PageMode { kPageFull=0, kPageGear=1, kPageRpm=2, kPageLaunch=3,
                kPageWarm=4, kPageCount=5, kShiftPageCount=3 };
static const int kShiftRpmDefault=6800, kShiftRpmMin=5000,
                 kShiftRpmMax=7500, kShiftRpmStep=100;
static const int kWarmTargetDefault=90, kWarmTargetMin=60,
                 kWarmTargetMax=120, kWarmTargetStep=5;
static const int kSplitCount=4;
static const int kSplitKmh[kSplitCount]={60,100,160,200};

struct Settings {
  int units;      // Units
  int shift_rpm;  // kShiftRpmMin..kShiftRpmMax, step kShiftRpmStep
  int mode;       // PageMode shown (section + SHIFT sub-page combined)
  int shift_page; // last SHIFT sub-page (FULL/GEAR/RPM), restored by tab
  int warm_target;  // oil-temp ready target, deg C (unverified)
  int dme_mode;     // DmeMode: Auto (detect) / Twin / Single
  int best_ms[kSplitCount];  // launch records, 0 = none yet
  Settings():units(kKmh),shift_rpm(kShiftRpmDefault),mode(kPageFull),
             shift_page(kPageFull),warm_target(kWarmTargetDefault),
             dme_mode(kDmeAuto){
    for(int i=0;i<kSplitCount;i++) best_ms[i]=0; }
};
inline Settings clamp_settings(Settings s){
  if(s.units!=kMph) s.units=kKmh;
  if(s.mode<0||s.mode>=kPageCount) s.mode=kPageFull;
  if(s.shift_page<0||s.shift_page>=kShiftPageCount)
    s.shift_page=kPageFull;
  if(s.mode<kShiftPageCount) s.shift_page=s.mode;  // SHIFT page wins
  if(s.shift_rpm<kShiftRpmMin) s.shift_rpm=kShiftRpmMin;
  if(s.shift_rpm>kShiftRpmMax) s.shift_rpm=kShiftRpmMax;
  s.shift_rpm=(s.shift_rpm+kShiftRpmStep/2)/kShiftRpmStep*kShiftRpmStep;
  if(s.warm_target<kWarmTargetMin) s.warm_target=kWarmTargetMin;
  if(s.warm_target>kWarmTargetMax) s.warm_target=kWarmTargetMax;
  s.warm_target=(s.warm_target+kWarmTargetStep/2)/kWarmTargetStep*
                kWarmTargetStep;
  if(s.dme_mode<kDmeAuto) s.dme_mode=kDmeAuto;
  if(s.dme_mode>kDmeSingle) s.dme_mode=kDmeSingle;
  for(int i=0;i<kSplitCount;i++)
    if(s.best_ms[i]<500||s.best_ms[i]>120000) s.best_ms[i]=0;
  return s; }
inline const char* units_name(int u){ return u==kMph?"mph":"km/h"; }
inline const char* dme_mode_name(int m){
  return m==kDmeTwin?"TWIN":m==kDmeSingle?"SINGLE":"AUTO"; }
inline const char* dme_mode_key(int m){
  return m==kDmeTwin?"twin":m==kDmeSingle?"single":"auto"; }
inline int dme_mode_from_key(const char*v){
  if(v&&!strcmp(v,"twin")) return kDmeTwin;
  if(v&&!strcmp(v,"single")) return kDmeSingle;
  return kDmeAuto; }
inline const char* mode_name(int m){
  return m==kPageGear?"GEAR":m==kPageRpm?"RPM":
         m==kPageLaunch?"LAUNCH":m==kPageWarm?"WARM-UP":"FULL"; }
inline const char* mode_key(int m){
  return m==kPageGear?"gear":m==kPageRpm?"rpm":
         m==kPageLaunch?"launch":m==kPageWarm?"warmup":"full"; }
inline int section_of_mode(int m){
  return m==kPageLaunch?kSectionLaunch:
         m==kPageWarm?kSectionWarmUp:kSectionShift; }
inline const char* section_name(int s){
  return s==kSectionLaunch?"LAUNCH":s==kSectionWarmUp?"WARM-UP":"SHIFT"; }
inline int mode_from_key(const char*v){
  if(!v) return kPageFull;
  if(!strcmp(v,"gear")) return kPageGear;
  if(!strcmp(v,"rpm")) return kPageRpm;
  if(!strcmp(v,"launch")) return kPageLaunch;
  if(!strcmp(v,"warmup")) return kPageWarm;
  return kPageFull; }
// Display speed in the chosen unit from the raw (assumed km/h) value.
inline float display_speed(float raw_kmh,int units){
  return units==kMph?raw_kmh*0.621371f:raw_kmh; }
inline float speed_scale_max(int units){ return units==kMph?160.0f:200.0f; }

// ---- persistence format: tolerant key=value lines, unknown keys ignored,
// invalid values fall back to defaults via clamp_settings(). ----
inline int serialize_settings(const Settings&s,char*out,size_t n){
  Settings c=clamp_settings(s);
  int w=snprintf(out,n,"units=%s\nshift_rpm=%d\nmode=%s\n"
                       "shift_page=%s\nwarm_target=%d\ndme_mode=%s\n",
                  c.units==kMph?"mph":"kmh",c.shift_rpm,mode_key(c.mode),
                  mode_key(c.shift_page),c.warm_target,
                  dme_mode_key(c.dme_mode));
  for(int i=0;i<kSplitCount&&w>0&&(size_t)w<n;i++)
    if(c.best_ms[i]>0)
      w+=snprintf(out+w,n-w,"best_%d=%d\n",kSplitKmh[i],c.best_ms[i]);
  return w; }
inline int parse_int_clamped(const char*v){  // atoi overflow is UB
  long n=strtol(v,NULL,10);
  if(n<-1000000)n=-1000000; if(n>1000000)n=1000000; return (int)n; }
inline Settings parse_settings(const char*text){
  Settings s; if(!text) return s;
  const char*p=text;
  while(*p){
    const char*eol=strchr(p,'\n'); size_t len=eol?(size_t)(eol-p):strlen(p);
    char line[64]; if(len>=sizeof line) len=sizeof line-1;
    memcpy(line,p,len); line[len]=0;
    if(len&&line[len-1]=='\r') line[len-1]=0;  // tolerate CRLF edits
    char*eq=strchr(line,'=');
    if(eq){ *eq=0; const char*v=eq+1;
      if(!strcmp(line,"units")) s.units=!strcmp(v,"mph")?kMph:kKmh;
      else if(!strcmp(line,"shift_rpm")) s.shift_rpm=parse_int_clamped(v);
      else if(!strcmp(line,"mode")) s.mode=mode_from_key(v);
      else if(!strcmp(line,"shift_page")){
        int sp=mode_from_key(v);
        if(sp<kShiftPageCount) s.shift_page=sp; }
      else if(!strcmp(line,"warm_target")) s.warm_target=parse_int_clamped(v);
      else if(!strcmp(line,"dme_mode")) s.dme_mode=dme_mode_from_key(v);
      else for(int i=0;i<kSplitCount;i++){ char k[16];
        snprintf(k,sizeof k,"best_%d",kSplitKmh[i]);
        if(!strcmp(line,k)) s.best_ms[i]=parse_int_clamped(v); }
    }
    if(!eol) break; p=eol+1; }
  return clamp_settings(s); }

// ---- live-settings mirror (declared --setting in release/package.args) ----
// Manager/phone values mirror the OPTIONS rows. package.py allows at most
// 6 choices per setting, so shift_rpm declares a subset (6000..7200); the
// on-car OPTIONS menu keeps the full 5000..7500 step-100 range. Unknown
// keys/values are ignored (never reset a setting to its default).
// Returns true only on a real change. debug_log has no OPTIONS row and
// is handled in main (log_set_debug), not here.
inline bool apply_live_setting(Settings&s,const char*key,const char*value){
  if(!key||!value) return false;
  Settings before=s;
  if(!strcmp(key,"units")){
    if(!strcmp(value,"mph")) s.units=kMph;
    else if(!strcmp(value,"kmh")) s.units=kKmh;
    else return false; }
  else if(!strcmp(key,"shift_rpm")){
    // Declared choices only; anything else (incl. in-range OPTIONS-only
    // values like 6900) is not a live-settings value: ignore it.
    static const int kChoices[]={6000,6400,6600,6800,7000,7200};
    int v=parse_int_clamped(value); bool ok=false;
    for(size_t i=0;i<sizeof kChoices/sizeof kChoices[0];i++)
      if(v==kChoices[i]) ok=true;
    if(!ok) return false;
    s.shift_rpm=v; }
  else if(!strcmp(key,"mode")){
    if(!strcmp(value,"full")||!strcmp(value,"gear")||
       !strcmp(value,"rpm")||!strcmp(value,"launch")||
       !strcmp(value,"warmup")) s.mode=mode_from_key(value);
    else return false; }
  else if(!strcmp(key,"warm_target")){
    static const int kChoices[]={70,80,90,100,110};
    int v=parse_int_clamped(value); bool ok=false;
    for(size_t i=0;i<sizeof kChoices/sizeof kChoices[0];i++)
      if(v==kChoices[i]) ok=true;
    if(!ok) return false;
    s.warm_target=v; }
  else if(!strcmp(key,"dme_mode")){
    if(!strcmp(value,"auto")||!strcmp(value,"twin")||
       !strcmp(value,"single")) s.dme_mode=dme_mode_from_key(value);
    else return false; }
  else return false;
  s=clamp_settings(s);
  return s.units!=before.units||s.shift_rpm!=before.shift_rpm||
         s.mode!=before.mode||s.shift_page!=before.shift_page||
         s.warm_target!=before.warm_target||
         s.dme_mode!=before.dme_mode; }
// Dual-source precedence (no app->Manager write API): a live value is
// applied when it changes while running, or at startup when it differs
// from the last live value this app recorded (phone edit while closed).
// At startup with no record yet, saved OPTIONS win (record only); with
// no saved OPTIONS, the live value is the initial setting.
inline bool live_should_apply(bool startup,bool marker_present,
                              bool marker_equals,bool options_saved){
  // With a marker, only a key whose manager value actually changed
  // applies -- at startup or while running. Applying every key on
  // any live change would clobber on-car OPTIONS edits to the other
  // keys with the manager's stale snapshot.
  if(marker_present) return !marker_equals;
  if(!startup) return true;  // no marker: cannot diff, apply snapshot
  return !options_saved; }
// Status capability line (<=24 printable ASCII, tick() throttles to 1 Hz):
// "6120 rpm G3", "SHIFT 6900 G3" at/above the shift point, "-- rpm --".
inline void format_status(char*out,size_t n,bool rpm_valid,float rpm,
                          const char*gear,int shift_rpm){
  if(!rpm_valid||!(rpm==rpm)){ snprintf(out,n,"-- rpm --"); return; }
  int r=(int)(rpm+0.5f); if(r<0)r=0; if(r>12000)r=12000;
  if(r>=shift_rpm) snprintf(out,n,"SHIFT %d G%s",r,gear?gear:"--");
  else snprintf(out,n,"%d rpm G%s",r,gear?gear:"--"); }

// ---- Launch sprint timer (MLaunch Ready state + km/h splits) ----
// Arm only at a standstill (fresh speed <= 2 km/h, internal gate, no
// warning text). The clock starts when speed crosses 5 km/h, back-
// interpolated to the 0 crossing between samples; each split time is
// the interpolated threshold crossing, so coarse integer car-data
// speed samples do not quantise the result to the sample period.
// Speed raw is km/h (confirmed by Moe 2026-12-17):
// splits are labelled km/h and are only as true as that assumption.
enum LaunchPhase { kLaunchIdle=0, kLaunchReady, kLaunchRunning,
                   kLaunchDone };
struct LaunchState {
  int phase; uint64_t start_ms; int split_ms[kSplitCount];
  bool new_best[kSplitCount]; bool aborted;
  bool last_valid; float last_kmh; uint64_t last_ms;
  LaunchState():phase(kLaunchIdle),start_ms(0),aborted(false),
                last_valid(false),last_kmh(0),last_ms(0){
    for(int i=0;i<kSplitCount;i++){ split_ms[i]=0; new_best[i]=false; } }
};
inline uint64_t launch_crossing(uint64_t t0,float v0,uint64_t t1,float v1,
                                float thr){
  if(t1<=t0||v1<=v0) return t1;
  float f=(thr-v0)/(v1-v0); if(f<0)f=0; if(f>1)f=1;
  return t0+(uint64_t)(f*(float)(t1-t0)+0.5f); }
// Feed one speed sample. Returns true when a persisted best changed
// (main saves silently; no toast mid-run).
inline bool launch_feed(LaunchState&L,Settings&set,bool valid,float kmh,
                        uint64_t now_ms){
  bool best_changed=false;
  bool prev_valid=L.last_valid; float prev_kmh=L.last_kmh;
  uint64_t prev_ms=L.last_ms;
  if(L.phase==kLaunchReady&&valid&&kmh>5.0f){
    L.start_ms=(prev_valid&&prev_ms<now_ms&&prev_kmh<=5.0f)
      ? launch_crossing(prev_ms,prev_kmh,now_ms,kmh,0.0f) : now_ms;
    L.phase=kLaunchRunning; }
  if(L.phase==kLaunchRunning){
    if(!valid){ L.aborted=true; L.phase=kLaunchDone; }
    else {
      for(int i=0;i<kSplitCount;i++)
        if(!L.split_ms[i]&&kmh>=(float)kSplitKmh[i]){
          uint64_t at=(prev_valid&&prev_ms<now_ms&&
                       prev_kmh<(float)kSplitKmh[i])
            ? launch_crossing(prev_ms,prev_kmh,now_ms,kmh,
                              (float)kSplitKmh[i]) : now_ms;
          int ms=at>L.start_ms?(int)(at-L.start_ms):0;
          if(ms>=500){ L.split_ms[i]=ms;
            if(!set.best_ms[i]||ms<set.best_ms[i]){
              set.best_ms[i]=ms; L.new_best[i]=true;
              best_changed=true; } } }
      if(L.split_ms[kSplitCount-1]) L.phase=kLaunchDone;
      else if(kmh<=2.0f&&now_ms>L.start_ms+1000){
        L.aborted=!L.split_ms[1];  // stopped before 0-100 = aborted
        L.phase=kLaunchDone; }
      else if(now_ms>L.start_ms+60000){ L.aborted=true;
        L.phase=kLaunchDone; } } }
  L.last_valid=valid; L.last_kmh=kmh; L.last_ms=now_ms;
  return best_changed; }
// Push/tap on the Launch page: Idle/Done -> arm (standstill only),
// Ready/Running -> reset to Idle. True when the phase changed.
inline bool launch_toggle(LaunchState&L){
  if(L.phase==kLaunchReady||L.phase==kLaunchRunning){
    L.phase=kLaunchIdle; L.aborted=false; return true; }
  if(!L.last_valid||L.last_kmh>2.0f) return false;  // must be stopped
  for(int i=0;i<kSplitCount;i++){ L.split_ms[i]=0; L.new_best[i]=false; }
  L.aborted=false; L.start_ms=0; L.phase=kLaunchReady; return true; }
inline int launch_elapsed_ms(const LaunchState&L,uint64_t now_ms){
  if(L.phase==kLaunchRunning)
    return now_ms>L.start_ms?(int)(now_ms-L.start_ms):0;
  if(L.phase==kLaunchDone)
    for(int i=kSplitCount-1;i>=0;i--)
      if(L.split_ms[i]) return L.split_ms[i];
  return 0; }

// ---- Warm-up readiness (governing = colder bank, never averaged) ----
enum WarmStatus { kWarmNoData=0, kWarmCold, kWarmWarming, kWarmReady };
inline WarmStatus warm_status(bool oil_valid,float oil_min,
                              bool cool_valid,float cool_min,int target){
  if(!oil_valid) return kWarmNoData;
  if(oil_min>=(float)target&&(!cool_valid||cool_min>=75.0f))
    return kWarmReady;
  if(oil_min>=(float)target-25.0f) return kWarmWarming;
  return kWarmCold; }

// ---- Options menu / page UI state machine ----
// Rows: 0 units, 1 shift point, 2 page/mode, 3 warm-up target,
// 4 DME mode (Auto/Twin/Single), 5 done.
static const int kMenuRows=6;
enum ToastKind { kToastNone=0, kToastSaved, kToastNotSaved };
struct UiState {
  Settings set; LaunchState launch;
  bool menu_open; bool editing; int sel;
  bool top_focus; int top_sel;  // controller focus on SHIFT|LAUNCH|WARM-UP
  int press_x, press_y;  // finger currently down (-1 = none), for render
  int toast_kind; uint64_t toast_until_ms;  // settings-saved feedback
  UiState():menu_open(false),editing(false),sel(0),top_focus(false),top_sel(0),press_x(-1),press_y(-1),
            toast_kind(kToastNone),toast_until_ms(0){}
};
// Saved-feedback toast: shown on a settings change and again when the
// menu closes (main marks it after persisting; render only reads it).
inline void ui_show_toast(UiState&u,int kind,uint64_t now_ms){
  u.toast_kind=kind; u.toast_until_ms=now_ms+2200; }
inline bool ui_toast_visible(const UiState&u,uint64_t now_ms){
  return u.toast_kind!=kToastNone&&now_ms<u.toast_until_ms; }
enum UiAction { kUiNone=0, kUiChanged, kUiCloseMenu, kUiExitApp,
                kUiLaunchToggle };
// Switch top-menu section (tab tap / tilt). SHIFT restores the last
// SHIFT sub-page. Returns true on a real change (persist).
inline bool ui_set_section(UiState&u,int section){
  u.top_focus=false;
  if(section<0||section>=kSectionCount) return false;
  int target=section==kSectionLaunch?kPageLaunch:
             section==kSectionWarmUp?kPageWarm:u.set.shift_page;
  if(target==u.set.mode) return false;
  u.set.mode=target; return true; }
// Controller top-menu focus: tilt up focuses the
// SHIFT|LAUNCH|WARM-UP tabs, rotate/tilt L-R selects, push
// activates, tilt down/Back returns to the page body (never exits).
inline void ui_top_open(UiState&u){
  u.top_focus=true; u.top_sel=section_of_mode(u.set.mode); }
inline void ui_top_move(UiState&u,int detents){
  if(!u.top_focus) return;
  if(detents>24)detents=24; if(detents<-24)detents=-24;
  int s=u.top_sel+detents;
  if(s<0)s=0; if(s>=kSectionCount)s=kSectionCount-1;  // clamp, tab style
  u.top_sel=s; }
// Diag poll interval by page (page-poll build): WARM-UP shows diag
// temps -> back-to-back; FULL/GEAR show R/L diag RPM pill -> 2 Hz;
// RPM/LAUNCH/menu show only car-data values -> 1 Hz presence/fallback.
inline int shift_diag_interval_ms(int mode,bool menu_open){
  if(menu_open) return 1000;
  return mode==kPageWarm?0:1000; }  // CDS primary; diag pill/presence 1 Hz;
// Adjust one setting by dir (+1/-1); returns true only on a real change
// (so spinning against a clamp does not rewrite settings.txt). Shift
// point clamps (no wrap, so a long spin cannot jump 7500 -> 5000);
// units are set by direction (+1 mph, -1 km/h: a multi-detent wheel
// event cannot toggle back by parity); row 2 cycles the SHIFT
// sub-page only (FULL/GEAR/RPM) -- never into LAUNCH/WARM-UP, which
// are top-menu sections, not scroll pages.
inline bool adjust_setting(Settings&s,int row,int dir){
  if(dir==0) return false; dir=dir>0?1:-1;
  Settings before=s;
  if(row==0) s.units=dir>0?kMph:kKmh;
  else if(row==1){ s.shift_rpm+=dir*kShiftRpmStep;
    if(s.shift_rpm<kShiftRpmMin)s.shift_rpm=kShiftRpmMin;
    if(s.shift_rpm>kShiftRpmMax)s.shift_rpm=kShiftRpmMax; }
  else if(row==2){ s.shift_page=
      (s.shift_page+dir+kShiftPageCount)%kShiftPageCount;
    if(s.mode<kShiftPageCount) s.mode=s.shift_page; }
  else if(row==3){ s.warm_target+=dir*kWarmTargetStep;
    if(s.warm_target<kWarmTargetMin)s.warm_target=kWarmTargetMin;
    if(s.warm_target>kWarmTargetMax)s.warm_target=kWarmTargetMax; }
  else if(row==4){ int dm=s.dme_mode+dir;  // AUTO->TWIN->SINGLE, clamped
    s.dme_mode=dm<kDmeAuto?kDmeAuto:(dm>kDmeSingle?kDmeSingle:dm); }
  s=clamp_settings(s);
  return s.units!=before.units||s.shift_rpm!=before.shift_rpm||
         s.mode!=before.mode||s.shift_page!=before.shift_page||
         s.warm_target!=before.warm_target||
         s.dme_mode!=before.dme_mode; }
// Wheel: menu closed -> cycle SHIFT sub-pages only (LAUNCH/WARM-UP
// ignore the wheel; the top menu is not scroll). Menu open -> scroll
// rows, or adjust the value while editing. True = settings changed.
inline bool ui_wheel(UiState&u,int detents){
  if(detents==0) return false;
  if(u.top_focus&&!u.menu_open){ ui_top_move(u,detents); return false; }
  if(!u.menu_open&&u.set.mode>=kShiftPageCount) return false;
  int dir=detents>0?1:-1, steps=detents>0?detents:-detents;
  if(steps>24) steps=24;  // one flick cannot spin the shift point away
  bool changed=false;
  for(int i=0;i<steps;i++){
    if(!u.menu_open){ if(adjust_setting(u.set,2,dir)) changed=true; }
    else if(u.editing){ if(adjust_setting(u.set,u.sel,dir)) changed=true; }
    else u.sel=(u.sel+dir+kMenuRows)%kMenuRows; }
  return changed; }
// Push: menu closed -> open Options, except on the Launch page where
// push arms/resets the sprint timer (OPTION key / OPTIONS tap still
// open the menu there). On a value row -> start/stop editing; on
// Done -> close. Returns kUiChanged when a value edit was confirmed.
inline UiAction ui_push(UiState&u){
  if(u.top_focus&&!u.menu_open){
    int sel=u.top_sel; u.top_focus=false;
    return ui_set_section(u,sel)?kUiChanged:kUiNone; }
  if(!u.menu_open&&u.set.mode==kPageLaunch){
    launch_toggle(u.launch); return kUiLaunchToggle; }
  if(!u.menu_open){ u.menu_open=true; u.editing=false; u.sel=0;
    return kUiNone; }
  if(u.sel>=kMenuRows-1){ u.menu_open=false; u.editing=false;
    return kUiCloseMenu; }
  u.editing=!u.editing;
  return u.editing?kUiNone:kUiChanged; }
// Back: editing -> stop editing (value kept); menu -> close menu;
// main screen -> exit app. Menu key / EXIT button exit from anywhere
// (handled in main, unchanged).
inline UiAction ui_back(UiState&u){
  if(u.top_focus&&!u.menu_open){ u.top_focus=false; return kUiNone; }
  if(u.menu_open&&u.editing){ u.editing=false; return kUiChanged; }
  if(u.menu_open){ u.menu_open=false; return kUiCloseMenu; }
  return kUiExitApp; }
inline void ui_option_key(UiState&u){  // OPTION key toggles the menu
  u.top_focus=false;
  u.menu_open=!u.menu_open; u.editing=false; if(u.menu_open)u.sel=0; }
// Tilt left/right: adjust selected value in menu; on the main screen
// switch the top menu SHIFT | LAUNCH | WARM-UP (clamped at the ends,
// like a tab bar -- not a scroll page).
inline bool ui_tilt(UiState&u,int dir){
  if(u.top_focus&&!u.menu_open){ ui_top_move(u,dir); return false; }
  if(u.menu_open&&u.sel<kMenuRows-1)
    return adjust_setting(u.set,u.sel,dir);
  if(!u.menu_open)
    return ui_set_section(u,section_of_mode(u.set.mode)+(dir>0?1:-1));
  return false; }

// ---- touch: gesture classifier + hit geometry ----
// SDK contract (docs/api.md "Touch pointer input"): commit a tap on Up,
// discard it on Cancel. Acting on Down (the old code) fired on every
// brush and could not tell a tap from the start of a swipe, so no swipe
// existed at all. Phases mirror nbt::touch::Phase values; main passes
// (int)ev.phase, keeping this header SDK-free and unit-testable.
enum TouchPhase { kTouchDown=1, kTouchMove=2, kTouchUp=3, kTouchCancel=4 };
enum GestureKind { kGestureNone=0, kGestureTap, kGestureSwipe };
struct Gesture { int kind,x,y,dx,dy;  // x,y = where the finger landed
  Gesture():kind(kGestureNone),x(0),y(0),dx(0),dy(0){} };
struct TouchTracker {
  bool active; int x0,y0,x,y;
  TouchTracker():active(false),x0(0),y0(0),x(0),y(0){}
  // Feed one SDK event; returns a finished Gesture only on Up.
  Gesture feed(int phase,int px,int py){
    Gesture g;
    if(phase==kTouchDown){ active=true; x0=x=px; y0=y=py; return g; }
    if(phase==kTouchMove){ if(active){ x=px; y=py; } return g; }
    if(phase==kTouchCancel){ active=false; return g; }  // discard
    if(phase!=kTouchUp||!active) return g;
    active=false; x=px; y=py;
    g.x=x0; g.y=y0; g.dx=px-x0; g.dy=py-y0;
    int ax=g.dx<0?-g.dx:g.dx, ay=g.dy<0?-g.dy:g.dy;
    if(ax<28&&ay<28) g.kind=kGestureTap;               // finger jitter ok
    else if((ax>=56&&ax*2>=ay*3)||(ay>=56&&ay*2>=ax*3))
      g.kind=kGestureSwipe;                            // dominant axis
    return g; }  // a short/diagonal drag is neither: nothing fires
};
// Signed step count for a swipe: 1 per `per` px past the first, capped
// so one flick cannot spin a value across its whole range.
inline int swipe_steps(int dist,int per){
  int a=dist<0?-dist:dist, n=1+(a-56)/per;
  if(n>5)n=5; return dist<0?-n:n; }

struct Rect { int x,y,w,h; };
// Drawn OPTIONS pill, bottom-right (right edge on the 38px margin).
// Wide enough for the MDeck bars (14px tall = 17px wide) + gap + the
// full OPTIONS word with even padding; the logo must not cover the O.
static const Rect kOptionsBtn={1222,458,180,42};
// Hit area is deliberately larger than the pill (finger, not cursor):
// padded into the empty footer corner, clear of the RPM pill.
static const Rect kOptionsHit={1210,442,204,86};
// Visible X EXIT button, pinned to the header's right margin. Its
// position never moves: the status (SIM/LIVE/CAR DATA) pill is drawn
// ending 12px to its left, however wide that pill is. Hit area is the
// button padded for a finger, still inside the header band.
static const Rect kExitBtn={1298,10,104,30};
static const Rect kExitHit={1286,0,128,52};
// Top menu tabs, centred in the header between the MDeck mark
// (ends x=111) and the status pill (starts >=1139 even for CAR DATA).
// Drawn 220x36 at y=7 inside a 692x40 container; hit fills the 52px
// header band so a finger cannot miss vertically.
inline bool rect_hit(const Rect&r,int x,int y);  // defined below
static const Rect kTopMenuBox={374,5,692,40};
static const Rect kTopTab[kSectionCount]={
  {382,7,220,36},{610,7,220,36},{838,7,220,36}};
inline Rect top_tab_hit(int i){
  Rect r=kTopTab[i]; r.x-=4; r.y=0; r.w+=8; r.h=52; return r; }
inline int top_tab_at(int x,int y){
  for(int i=0;i<kSectionCount;i++) if(rect_hit(top_tab_hit(i),x,y)) return i;
  return -1; }
// 6 rows: panel 58..482, rows pitch 54 from y+72 (last row ends
// 446), hint line below at panel bottom-30; fits 1440x540 with the
// saved toast (494) clear underneath.
static const Rect kMenuPanel={420,58,600,424};
inline Rect menu_row_rect(int row){
  Rect r={kMenuPanel.x+28,kMenuPanel.y+72+row*54,kMenuPanel.w-56,46};
  return r; }
// Row hit area fills the 54px pitch (no dead gap between rows).
inline Rect menu_row_hit(int row){
  Rect r=menu_row_rect(row); r.y-=4; r.h=54; return r; }
// Launch ARM/RESET button, inside the timer card (drawn in
// app_render page_launch; hit padded for a finger).
static const Rect kLaunchArmBtn={70,384,220,52};
static const Rect kLaunchArmHit={58,372,244,76};
inline bool rect_hit(const Rect&r,int x,int y){
  return x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h; }
inline int menu_row_at(int x,int y){
  for(int i=0;i<kMenuRows;i++) if(rect_hit(menu_row_hit(i),x,y)) return i;
  return -1; }
// Tap on main screen (EXIT button is checked in main first).
// Top-menu tab switches section; OPTIONS opens the menu; LAUNCH ARM
// button arms/resets; in SHIFT left edge = previous sub-page,
// elsewhere = next; LAUNCH/WARM-UP body taps never page-switch.
// Returns true when settings changed (persist).
inline bool ui_touch_main(UiState&u,int x,int y){
  u.top_focus=false;
  int tab=top_tab_at(x,y);
  if(tab>=0) return ui_set_section(u,tab);
  if(rect_hit(kOptionsHit,x,y)){ u.menu_open=true; u.editing=false;
    u.sel=0; return false; }
  if(u.set.mode==kPageLaunch&&rect_hit(kLaunchArmHit,x,y)){
    launch_toggle(u.launch); return false; }  // arm/reset, not a page tap
  if(u.set.mode>=kShiftPageCount) return false;  // not scroll pages
  adjust_setting(u.set,2,x<240?-1:1); return true; }
// Tap in menu: left half of a row steps its value back, right half
// steps it forward (the old code only ever stepped forward, so the
// shift point could never be lowered by touch). Done or a tap outside
// the panel closes. Returns true when settings changed.
inline bool ui_touch_menu(UiState&u,int x,int y){
  if(!rect_hit(kMenuPanel,x,y)){ u.menu_open=false; u.editing=false;
    return false; }
  int i=menu_row_at(x,y); if(i<0) return false;
  u.sel=i; u.editing=false;
  if(i>=kMenuRows-1){ u.menu_open=false; return false; }
  Rect r=menu_row_rect(i);
  return adjust_setting(u.set,i,x<r.x+r.w/2?-1:1); }
// Swipe on main screen: SHIFT sub-pages only (left/up = next,
// right/down = previous). LAUNCH/WARM-UP never swipe-switch.
inline bool ui_swipe_main(UiState&u,int dx,int dy){
  if(u.set.mode>=kShiftPageCount) return false;
  int ax=dx<0?-dx:dx, ay=dy<0?-dy:dy;
  adjust_setting(u.set,2,(ax>=ay?dx:dy)<0?1:-1); return true; }
// Swipe in menu: horizontal on a row adjusts it (steps by distance),
// vertical scrolls the selection (swipe up = selection moves down).
// Returns true when settings changed.
inline bool ui_swipe_menu(UiState&u,int x,int y,int dx,int dy){
  int ax=dx<0?-dx:dx, ay=dy<0?-dy:dy;
  if(ax>=ay){ int i=menu_row_at(x,y);
    if(i<0||i>=kMenuRows-1) return false;
    u.sel=i; u.editing=false;
    int n=swipe_steps(dx,110); bool changed=false;
    for(int k=0;k<(n<0?-n:n);k++)
      if(adjust_setting(u.set,i,n<0?-1:1)) changed=true;
    return changed; }
  int n=swipe_steps(dy,54);  // dy<0 (up) -> n<0 -> sel increases
  u.sel-=n; u.editing=false;
  if(u.sel<0)u.sel=0; if(u.sel>=kMenuRows)u.sel=kMenuRows-1;
  return false; }

} // namespace mdeck
