// Native QNX program (NOT module/guest: Diag init fails there, SDK api.md).
// Read-only: only Diag::read (UDS 22). No clear/codes/control/routine/write.
// Health check (NBT_LAUNCH=check) exits 0 before any window/GL. Mock/sim
// data exists only in the separate desktop build (-DMDECK_SIM, src/sim.cpp).
// Bridge 1.20, touch optional (controller fallback), status +
// live-settings declared (release/package.args), Beat heartbeat around
// post-ready GL setup. Version is passed to package.py at signing;
// this constant only stamps the log.
#include "app_render.hpp"
#include "nbt/app/car_data.hpp"
#include "nbt/app/clock.hpp"
#include "nbt/app/diag.hpp"
#include "nbt/app/lifecycle.hpp"
#include "nbt/app/log.hpp"
#include "nbt/app/video.hpp"
#include "nbt/controller/input.hpp"
#include "nbt/touch/input.hpp"
#include <GLES2/gl2.h>
#include <pthread.h>
#include <string.h>
#include <unistd.h>
using namespace mdeck;
static State g_state; static pthread_mutex_t g_mu=PTHREAD_MUTEX_INITIALIZER;
static volatile bool g_run=true;
static nbt::app::Lifecycle* g_lc=NULL;
// Editable settings (Options menu): persisted to the app-private folder
// (NBT_DATA_DIR/settings.txt). No data dir -> defaults, nothing written
// anywhere else. Main thread only (input callbacks + render loop).
static UiState g_ui; static char g_settings_path[512]="";
static const char* kVersion="0.3.2";
static bool g_options_saved=false;  // settings.txt existed at load
// DME mode mirrored for the poll thread (g_ui is main-thread only).
static volatile int g_dme_mode=kDmeAuto;
static void sync_dme_mode(){ g_dme_mode=g_ui.set.dme_mode; }
// Persist + toast the result on screen (SETTINGS SAVED / NOT SAVED):
// called on every settings change and when the Options menu closes,
// so the driver always gets confirmation. Never claims saved on a
// failed write.
static bool save_settings(bool toast=true){
  sync_dme_mode();
  bool ok=false;
  if(!g_settings_path[0])
    nbt::app::log_info("settings: no data dir, not saved");
  else {
    char buf[256]; serialize_settings(g_ui.set,buf,sizeof buf);
    char tmp[544]; snprintf(tmp,sizeof tmp,"%s.tmp",g_settings_path);
    FILE*f=fopen(tmp,"w");
    if(!f) nbt::app::log_info("settings: cannot open %s",tmp);
    else { fputs(buf,f); fflush(f); fsync(fileno(f));  // survive a power cut
      if(fclose(f)!=0){ nbt::app::log_info("settings: write %s failed",tmp);
        remove(tmp); }
      else if(rename(tmp,g_settings_path)!=0)
        nbt::app::log_info("settings: rename to %s failed",g_settings_path);
      else { ok=true;
        nbt::app::log_info("settings saved units=%s shift_rpm=%d mode=%s",
          units_name(g_ui.set.units),g_ui.set.shift_rpm,
          mode_name(g_ui.set.mode)); } } }
  if(toast) ui_show_toast(g_ui,ok?kToastSaved:kToastNotSaved,
                nbt::app::monotonic_ms());
  return ok; }
// Menu just closed (Done / outside tap / OPTION toggle): persist and
// toast, even if the last change already saved, so closing always
// confirms. Callers that already saved on close return before this.
static void toast_if_menu_closed(bool was_open){
  if(was_open&&!g_ui.menu_open) save_settings(); }
static void load_settings(const char*data_dir){
  if(!data_dir||!data_dir[0]){
    nbt::app::log_info("settings: no data dir, defaults"); return; }
  snprintf(g_settings_path,sizeof g_settings_path,"%s/settings.txt",data_dir);
  FILE*f=fopen(g_settings_path,"r");
  if(!f){ nbt::app::log_info("settings: none at %s, defaults",g_settings_path);
    return; }
  g_options_saved=true;
  char buf[512]; size_t n=fread(buf,1,sizeof buf-1,f); fclose(f); buf[n]=0;
  g_ui.set=parse_settings(buf); sync_dme_mode();
  nbt::app::log_info("settings loaded units=%s shift_rpm=%d mode=%s",
    units_name(g_ui.set.units),g_ui.set.shift_rpm,mode_name(g_ui.set.mode)); }
// Live-settings (Manager/phone mirror of OPTIONS; see settings.hpp for
// the precedence rule). Marker file records the last live values seen,
// so a phone edit made while the app was closed applies at startup
// while saved on-car OPTIONS are never clobbered by declared defaults.
// No data dir: no marker/OPTIONS persistence, live values apply as-is.
static char g_live_path[512]="";
static void apply_live_settings(nbt::app::Lifecycle&lc,bool startup){
  static const char*kKeys[5]={"units","shift_rpm","mode","warm_target",
                              "dme_mode"};
  // Marker: previous live snapshot, same key=value shape as settings.txt
  // (shift_rpm as a number, units kmh/mph, mode full/gear/rpm).
  char marker[5][16]={"","","","",""}; bool have_marker=false;
  if(g_live_path[0]){ FILE*f=fopen(g_live_path,"r");
    if(f){ have_marker=true; char buf[256];
      size_t n=fread(buf,1,sizeof buf-1,f); fclose(f); buf[n]=0;
      Settings m=parse_settings(buf);
      snprintf(marker[0],sizeof marker[0],"%s",m.units==kMph?"mph":"kmh");
      snprintf(marker[1],sizeof marker[1],"%d",m.shift_rpm);
      snprintf(marker[2],sizeof marker[2],"%s",mode_key(m.mode));
      snprintf(marker[3],sizeof marker[3],"%d",m.warm_target);
      snprintf(marker[4],sizeof marker[4],"%s",
               dme_mode_key(m.dme_mode)); } }
  bool changed=false, seen=false;
  char cur[5][16]={"","","","",""};
  for(int i=0;i<5;i++){
    const char*v=lc.settings().get(kKeys[i]);
    if(!v) continue; seen=true;
    snprintf(cur[i],sizeof cur[i],"%s",v);
    bool eq=have_marker&&!strcmp(marker[i],v);
    if(live_should_apply(startup,have_marker,eq,g_options_saved)){
      if(apply_live_setting(g_ui.set,kKeys[i],v)) changed=true;
      nbt::app::log_info("live-settings %s=%s applied",kKeys[i],v);
    } else if(startup)
      nbt::app::log_info("live-settings %s=%s kept OPTIONS value",kKeys[i],v);
  }
  const char*dbg=lc.settings().get("debug_log");
  if(dbg){ seen=true; nbt::app::log_set_debug(!strcmp(dbg,"on")); }
  if(changed) save_settings();
  // Record the live snapshot just seen (merge: keep marker values for
  // keys the manager did not supply this time).
  if(seen&&g_live_path[0]){
    char buf[224];
    const char*u=cur[0][0]?cur[0]:(have_marker?marker[0]:"kmh");
    const char*r=cur[1][0]?cur[1]:(have_marker?marker[1]:"6800");
    const char*md=cur[2][0]?cur[2]:(have_marker?marker[2]:"full");
    const char*wt=cur[3][0]?cur[3]:(have_marker?marker[3]:"90");
    const char*dm=cur[4][0]?cur[4]:(have_marker?marker[4]:"auto");
    snprintf(buf,sizeof buf,"units=%s\nshift_rpm=%s\nmode=%s\n"
             "warm_target=%s\ndme_mode=%s\n",u,r,md,wt,dm);
    char tmp[544]; snprintf(tmp,sizeof tmp,"%s.tmp",g_live_path);
    FILE*f=fopen(tmp,"w");
    if(f){ fputs(buf,f); fflush(f); fsync(fileno(f));
      if(fclose(f)==0) rename(tmp,g_live_path); else remove(tmp); } }
}
// Controller: OPTION opens/closes Options, wheel scrolls (menu) / cycles
// page (main) / changes value (editing), push selects, tilts adjust,
// Back closes menu then exits app, Menu exits app from anywhere.
static void on_controller(void*,const nbt_controller_wire_state&st,const nbt::controller::Event&ev){
  bool was_open=g_ui.menu_open;
  if(ev.pressed||ev.rotation) nbt::app::log_info("controller pressed=0x%x keys=0x%x rot=%d menu=%d sel=%d edit=%d",
    ev.pressed,st.keys,ev.rotation,g_ui.menu_open?1:0,g_ui.sel,g_ui.editing?1:0);
  if(ev.pressed&NBT_CONTROLLER_MENU){ nbt::app::log_info("exit: Menu"); if(g_lc) g_lc->request_stop(); return; }
  if(ev.pressed&NBT_CONTROLLER_BACK){
    if(ui_back(g_ui)==kUiExitApp){ nbt::app::log_info("exit: Back"); if(g_lc) g_lc->request_stop(); }
    else { nbt::app::log_info("options: Back closed menu/edit"); save_settings(); }
    return; }
  if(ev.pressed&NBT_CONTROLLER_OPTION){ ui_option_key(g_ui);
    nbt::app::log_info("options: %s",g_ui.menu_open?"open":"closed"); }
  if(ev.pressed&NBT_CONTROLLER_PUSH){
    UiAction a=ui_push(g_ui);
    if(a==kUiLaunchToggle)
      nbt::app::log_info("launch: push phase=%d speed=%.0f",
        g_ui.launch.phase,g_ui.launch.last_kmh);
    nbt::app::log_info("options: push menu=%d sel=%d edit=%d",
      g_ui.menu_open?1:0,g_ui.sel,g_ui.editing?1:0);
    if(a==kUiChanged) save_settings(); }  // Done close: toast below
  if(ev.pressed&NBT_CONTROLLER_TILT_LEFT){ if(ui_tilt(g_ui,-1)) save_settings(); }
  if(ev.pressed&NBT_CONTROLLER_TILT_RIGHT){ if(ui_tilt(g_ui,1)) save_settings(); }
  if(ev.pressed&NBT_CONTROLLER_TILT_UP){ if(ui_wheel(g_ui,-1)) save_settings(); }
  if(ev.pressed&NBT_CONTROLLER_TILT_DOWN){ if(ui_wheel(g_ui,1)) save_settings(); }
  if(ev.rotation){ bool ch=ui_wheel(g_ui,(int)ev.rotation);
    nbt::app::log_info("wheel rot=%d menu=%d sel=%d mode=%s",
      ev.rotation,g_ui.menu_open?1:0,g_ui.sel,mode_name(g_ui.set.mode));
    if(ch) save_settings(); }
  toast_if_menu_closed(was_open); }  // OPTION toggle / Done close
static TouchTracker g_touch;
static void on_touch(void*,const nbt::touch::Event&ev){
  // Tap commits on release, swipe scrolls (pages on main, selection/
  // value in Options), Cancel discards -- see settings.hpp. A tap on
  // the visible EXIT button (kExitHit) exits from anywhere, menu
  // included; a swipe starting there does not.
  Gesture g=g_touch.feed((int)ev.phase,ev.x,ev.y);
  if(ev.phase==nbt::touch::Down||ev.phase==nbt::touch::Move){
    g_ui.press_x=ev.x; g_ui.press_y=ev.y; }
  else { g_ui.press_x=-1; g_ui.press_y=-1; }
  if(g.kind==kGestureNone){
    if(ev.phase==nbt::touch::Down)
      nbt::app::log_info("touch down x=%d y=%d menu=%d",
        ev.x,ev.y,g_ui.menu_open?1:0);
    return; }
  nbt::app::log_info("touch %s x=%d y=%d dx=%d dy=%d menu=%d",
    g.kind==kGestureTap?"tap":"swipe",g.x,g.y,g.dx,g.dy,
    g_ui.menu_open?1:0);
  if(g.kind==kGestureTap&&rect_hit(kExitHit,g.x,g.y)){
    nbt::app::log_info("exit: EXIT button");
    if(g_lc) g_lc->request_stop(); return; }
  bool was_open=g_ui.menu_open, changed;
  if(g.kind==kGestureTap)
    changed=g_ui.menu_open?ui_touch_menu(g_ui,g.x,g.y)
                          :ui_touch_main(g_ui,g.x,g.y);
  else
    changed=g_ui.menu_open?ui_swipe_menu(g_ui,g.x,g.y,g.dx,g.dy)
                          :ui_swipe_main(g_ui,g.dx,g.dy);
  if(changed) save_settings();  // change toast
  toast_if_menu_closed(was_open); }  // Done / outside-tap close toast
static void put(int bank,int ci,Reading r){ pthread_mutex_lock(&g_mu);
  if(ci<0) g_state.bank[bank].rpm=r; else if(ci==99) g_state.trans=r;
  else g_state.bank[bank].ch[ci]=r; pthread_mutex_unlock(&g_mu); }
static bool rd(nbt::app::Diag&d,uint8_t ecu,uint16_t did,uint8_t*buf,size_t*n){
  uint8_t nrc=0; *n=0;
  return d.read(ecu,did,buf,64,n,&nrc)==nbt::app::Diag::kOk && *n>0; }
// Presence probe (RPM DID): diag kOk (even an NRC, size 0) proves the
// ECU answered; timeout/no-route is a miss; anything else (busy,
// refused, no channel) is inconclusive. 1 / -1 / 0 for DmeDetector.
static int probe(nbt::app::Diag&d,uint8_t ecu,uint8_t*buf,size_t*n){
  uint8_t nrc=0; *n=0;
  nbt::app::Diag::Status st=d.read(ecu,0x4000,buf,64,n,&nrc);
  if(st==nbt::app::Diag::kOk) return 1;
  if(st==nbt::app::Diag::kTimeout||st==nbt::app::Diag::kNoRoute)
    return -1;
  return 0; }
static void poll_car_data(nbt::app::CarData&car,uint64_t t){
  // Names declared --bridge-cds (release/package.args), nf-gauges route.
  // Raw JSON logged on change: speed unit is unconfirmed (shown km/h)
  // and gear/mode codes are verified against these lines in the car.
  // iDrive writes a value when it changes; an unchanged one is still
  // current, so it is re-stamped fresh each poll.
  static const char*kNames[5]={"engine.RPMSpeed","engine.temperature",
    "driving.speedActual","driving.gear","driving.mode"};
  static char last[5][201]; static uint64_t seqs[5]={0,0,0,0,0};
  for(int i=0;i<5;i++){ char v[201]; uint64_t seq=0;
    if(!car.read(kNames[i],v,sizeof v,&seq)) continue;
    if(seq!=seqs[i]||strcmp(v,last[i])){
      nbt::app::log_info("car-data %s raw='%s'",kNames[i],v);
      snprintf(last[i],sizeof last[i],"%s",v); seqs[i]=seq; }
    pthread_mutex_lock(&g_mu);
    switch(i){
      case 0: g_state.cd_rpm=dec_cd_rpm(v,t); break;
      case 1: g_state.cd_coolant=dec_cd_temp(v,"engine",t);
              g_state.cd_oil=dec_cd_temp(v,"oil",t); break;
      case 2: g_state.speed=dec_cd_speed(v,t); break;
      case 3: g_state.gear=dec_cd_gear(v,t); break;
      case 4: { int m=0; g_state.cd_mode_valid=dec_cd_mode(v,&m);
                if(g_state.cd_mode_valid) g_state.cd_mode=m; } break;
    }
    pthread_mutex_unlock(&g_mu); } }

static void* poll_thread(void*){
  nbt::app::Diag diag; const bool diag_ok=diag.init();
  nbt::app::CarData car; const bool car_ok=car.init();
  pthread_mutex_lock(&g_mu); g_state.diag_ok=diag_ok;
  g_state.car_data_ok=car_ok; pthread_mutex_unlock(&g_mu);
  nbt::app::log_info("mdeck-shift diag %s car-data %s",
    diag_ok?"ready":"unavailable",car_ok?"ready":"unavailable");
  uint8_t buf[64]; size_t n=0; uint64_t last_cd=0,last_temp=0;
  DmeDetector det; uint64_t last_probe[2]={0,0};
  while(g_run){ uint64_t t=nbt::app::monotonic_ms();
    if(diag_ok){
      // Probe both DMEs first (RPM DID): presence feeds the
      // single/twin layout. A miss only counts when the other DME
      // answered this same cycle; both silent stays unknown (twin).
      // A proven-absent DME is skipped and reprobed every
      // kDmeReprobeMs; forced Single skips DME2 entirely, forced
      // Twin probes always. Answering again = present immediately.
      int res[2]={0,0}; bool probed[2]={false,false};
      Reading rpmr[2];
      for(int b=0;b<2;b++){
        if(g_dme_mode==kDmeSingle&&b==1) continue;
        if(det.presence[b]==kDmeAbsent&&g_dme_mode!=kDmeTwin&&
           t-last_probe[b]<kDmeReprobeMs) continue;
        last_probe[b]=t; probed[b]=true;
        res[b]=probe(diag,bank_ecu(b),buf,&n);
        rpmr[b].at_ms=t;
        if(res[b]>0&&n>0) rpmr[b]=dec_rpm_4000(buf,n,t); }
      for(int b=0;b<2;b++) if(probed[b]){
        bool other=probed[1-b]&&res[1-b]>0;
        if(det.feed(b,res[b],other))
          nbt::app::log_info("dme %02x presence=%s (mode=%s)",
            bank_ecu(b),det.presence[b]==kDmeAbsent?"absent":
            (det.presence[b]==kDmePresent?"present":"unknown"),
            dme_mode_key(g_dme_mode)); }
      pthread_mutex_lock(&g_mu);
      g_state.dme_presence[0]=det.presence[0];
      g_state.dme_presence[1]=det.presence[1];
      pthread_mutex_unlock(&g_mu);
      for(int b=0;b<2;b++){
        // Skipped (absent/forced-single) bank invalidated so no
        // stale value can leak into the layout; never averaged.
        if(probed[b]) put(b,-1,rpmr[b]);
        else { Reading inv; inv.at_ms=t; put(b,-1,inv); } } }
    if(diag_ok&&t-last_temp>=1000){ last_temp=t;
      // Warm-up temps at 1 Hz (slow values; RPM stays every loop):
      // oil 5822 + coolant 4300 per bank (never averaged), trans
      // EGS 0x18 DID 6000. Failed reads invalidate -> "--". An
      // absent/forced-single DME2 is not read at all.
      for(int b=0;b<2;b++){ uint8_t ecu=bank_ecu(b); Reading inv;
        inv.at_ms=t;
        bool skip=(g_dme_mode==kDmeSingle&&b==1)||
                  (det.presence[b]==kDmeAbsent&&g_dme_mode!=kDmeTwin);
        if(skip){ put(b,1,inv); put(b,2,inv); continue; }
        if(rd(diag,ecu,0x5822,buf,&n)) put(b,1,dec_oil_temp(buf,n,t));
        else put(b,1,inv);
        if(rd(diag,ecu,0x4300,buf,&n)) put(b,2,dec_coolant(buf,n,t));
        else put(b,2,inv); }
      { Reading inv; inv.at_ms=t;
        if(rd(diag,0x18,0x6000,buf,&n)) put(0,99,dec_trans_temp(buf,n,t));
        else put(0,99,inv); } }
    if(car_ok&&t-last_cd>=200){ last_cd=t; poll_car_data(car,t); }
    usleep(120000); }
  diag.cancel(); return NULL; }
static const char* kVS="attribute vec2 p;varying vec2 v;void main(){v=p*0.5+0.5;gl_Position=vec4(p,0.,1.);}";
static const char* kFS="precision mediump float;varying vec2 v;uniform sampler2D t;"
 "void main(){gl_FragColor=texture2D(t,vec2(v.x,1.0-v.y));}";
static GLuint shader(GLenum ty,const char*src){ GLuint s=glCreateShader(ty);
  glShaderSource(s,1,&src,NULL); glCompileShader(s);
  GLint ok=0; glGetShaderiv(s,GL_COMPILE_STATUS,&ok);
  nbt::app::log_info("shader type=0x%x compile=%d glerr=0x%x",ty,ok,glGetError());
  return s; }
int main(int argc,char**argv){
  nbt::app::log_init("mdeck-shift");
  nbt::app::log_info("mdeck-shift v%s bridge=1.20 touch=optional "
    "status+live-settings declared",kVersion);
  nbt::app::Lifecycle lc; if(int rc=lc.init(argc,argv)) return rc;
  nbt::app::log_install_crash_handlers();
  if(lc.is_check_mode()){  // health check: exit 0, no window/GL/diag
    lc.send_ready(); lc.close_fds(); return 0; }
  load_settings(lc.data_dir());
  if(lc.data_dir()&&lc.data_dir()[0])
    snprintf(g_live_path,sizeof g_live_path,"%s/live_applied.txt",
             lc.data_dir());
  apply_live_settings(lc,true);  // phone edits while closed; OPTIONS kept
  bool sim=false;
#ifdef MDECK_SIM
  for(int i=1;i<argc;i++) if(!strcmp(argv[i],"--sim")) sim=true;
  if(sim) g_state=sim_shift();
#endif  // car build: no --sim, no mock data (sim is a separate desktop build)
  nbt::app::VideoEgl video; nbt::app::VideoConfig cfg={"MDeck Shift",1440,540};
  if(lc.is_user_mode() && !video.init(lc.surface_id(),&cfg)) return 1;
  if(!lc.send_ready()) return 1;
  pthread_t th; bool have_th=false;
  if(!sim && lc.is_user_mode()) have_th=pthread_create(&th,NULL,poll_thread,NULL)==0;
  // Heartbeat: Beat keeps the manager heartbeat up (250 ms thread, max
  // 30 s) while GL shader compile/link blocks the main loop after
  // send_ready(); the frame loop itself ticks every frame and diag
  // polling is on a worker thread, so no other Beat is needed.
  nbt::app::Lifecycle::Beat* beat=new nbt::app::Lifecycle::Beat(lc);
  GLuint prog=glCreateProgram();
  glAttachShader(prog,shader(GL_VERTEX_SHADER,kVS));
  glAttachShader(prog,shader(GL_FRAGMENT_SHADER,kFS));
  glLinkProgram(prog); { GLint ok=0; glGetProgramiv(prog,GL_LINK_STATUS,&ok); nbt::app::log_info("program link=%d glerr=0x%x",ok,glGetError()); } glUseProgram(prog);
  GLuint tex; glGenTextures(1,&tex); glBindTexture(GL_TEXTURE_2D,tex);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
  /* 1440x540 is NPOT: GLES2 requires clamp-to-edge or texture is incomplete (black) */
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
  delete beat; beat=NULL;  // GL setup done; frame loop ticks from here
  static FB fb; g_lc=&lc;
  nbt::controller::Input ctrl; nbt::touch::Pointer touch;
  nbt::app::log_info("input fds controller=%d touch=%d caps=%s",lc.controller_fd(),lc.touch_fd(),lc.bridge_caps());
  if(lc.touch_fd()<0)  // touch is OPTIONAL (bridge 1.20 package): the
    // manager may launch without it; controller (wheel/push/tilt/OPTION/
    // Back/Menu) is the full fallback, nothing touch-only is required.
    nbt::app::log_info("touch unavailable: touch_fd=-1 caps=%s "
      "(optional grant missing; controller fallback active)",
      lc.bridge_caps());
  while(!lc.stopping()){
    uint64_t now=nbt::app::monotonic_ms();
    nbt::app::HostEvent ev; while(video.poll_event(&ev)){
      bool was_open=g_ui.menu_open;
      if(ev.type==nbt::app::HostEvent::kClose) lc.request_stop();
      if(ev.type==nbt::app::HostEvent::kKeyDown && ev.key=='q') lc.request_stop();
      if(ev.type==nbt::app::HostEvent::kKeyDown && ev.key==nbt::app::kHostKeyEscape){
        UiAction a=ui_back(g_ui);
        if(a==kUiExitApp) lc.request_stop();
        else if(a==kUiChanged) save_settings(); }  // close: toast below
      if(ev.type==nbt::app::HostEvent::kKeyDown && ev.key=='o') ui_option_key(g_ui);
      if(ev.type==nbt::app::HostEvent::kKeyDown && ev.key=='\r'){
        UiAction a=ui_push(g_ui); if(a==kUiChanged) save_settings(); }
      if(ev.type==nbt::app::HostEvent::kKeyDown && ev.key==' '){
        if(ui_wheel(g_ui,1)) save_settings(); }
      toast_if_menu_closed(was_open); }
    if(lc.controller_fd()>=0) ctrl.poll(lc.controller_fd(),on_controller,NULL);
    if(lc.touch_fd()>=0) touch.poll(lc.touch_fd(),1440,540,on_touch,NULL);
    State snap; pthread_mutex_lock(&g_mu); snap=g_state; pthread_mutex_unlock(&g_mu);
    // Launch timer fed every frame from fresh car-data speed; a new
    // persisted best saves silently (no toast mid-run).
    if(launch_feed(g_ui.launch,g_ui.set,fresh(snap.speed,now),
                   snap.speed.value,now)){
      nbt::app::log_info("launch: new best saved");
      save_settings(false); }
    render_shift(fb,snap,now,g_ui);
    glViewport(0,0,video.window_width(),video.window_height());
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGB,FB::W,FB::H,0,GL_RGB,GL_UNSIGNED_BYTE,fb.px);
    float quad[]={-1,-1,1,-1,-1,1,1,1};
    GLint loc=glGetAttribLocation(prog,"p");
    glEnableVertexAttribArray(loc); glVertexAttribPointer(loc,2,GL_FLOAT,GL_FALSE,0,quad);
    glDrawArrays(GL_TRIANGLE_STRIP,0,4); video.swap();
    // Status capability: <=24-char line, tick() sends at most 1 Hz and
    // reloads live-settings; apply phone edits the frame they arrive.
    float rpm=0; bool from_cd=false; int sb=0;
    bool single=single_dme_layout(g_ui.set.dme_mode,snap,&sb);
    bool rpm_ok=effective_rpm(snap,now,&rpm,&from_cd,single?sb:-1);
    char gear[8]; gear_text(gear,sizeof gear,snap.gear);
    if(!snap.gear.valid||!fresh_gear(snap.gear,now))
      snprintf(gear,sizeof gear,"--");
    char status[32];
    format_status(status,sizeof status,rpm_ok,rpm,gear,g_ui.set.shift_rpm);
    bool changed=false; lc.tick(now,status,&changed);
    if(changed){ nbt::app::log_info("live-settings changed");
      apply_live_settings(lc,false); }
    usleep(33000); }
  g_run=false; if(have_th) pthread_join(th,NULL);
  video.shutdown(); lc.close_fds(); return 0; }
