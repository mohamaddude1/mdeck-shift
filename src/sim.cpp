// Desktop simulator: sim + invalid states to PPM (Makefile converts to PNG).
#include "app_render.hpp"
#include <stdio.h>
using namespace mdeck;
static FB fb;
static void write_ppm(const char*path){ FILE*f=fopen(path,"wb");
  fprintf(f,"P6\n%d %d\n255\n",FB::W,FB::H); fwrite(fb.px,1,sizeof fb.px,f); fclose(f);
  printf("%s\n",path); }
int main(int argc,char**argv){ const char*out=argc>1?argv[1]:"."; char p[512];
  State s=sim_shift(); UiState u; render_shift(fb,s,0,u);
  snprintf(p,sizeof p,"%s/shift-sim.ppm",out); write_ppm(p);
  s.bank[0].rpm.value=6950; s.bank[1].rpm.value=6900; render_shift(fb,s,0,u);
  snprintf(p,sizeof p,"%s/shift-flash.ppm",out); write_ppm(p);
  State cd; cd.car_data_ok=true;  // diag dead, car-data fallback layout
  cd.cd_rpm.valid=true; cd.cd_rpm.value=812;
  cd.speed.valid=true; cd.speed.value=0;
  cd.gear.valid=true; cd.gear.gear=-2; cd.gear.raw_code=3;
  render_shift(fb,cd,0,u);
  snprintf(p,sizeof p,"%s/shift-cardata.ppm",out); write_ppm(p);
  State dead; render_shift(fb,dead,0,u);
  snprintf(p,sizeof p,"%s/shift-nodiag.ppm",out); write_ppm(p);
  // Options menu open, editing the shift point, saved toast showing
  // below the panel (must not cover rows, hint or OPTIONS).
  s=sim_shift(); u.menu_open=true; u.sel=1; u.editing=true;
  ui_show_toast(u,kToastSaved,0);
  render_shift(fb,s,0,u);
  snprintf(p,sizeof p,"%s/shift-options.ppm",out); write_ppm(p);
  // Saved toast on the main screen (after a change / menu close).
  u=UiState(); ui_show_toast(u,kToastSaved,0);
  render_shift(fb,s,0,u);
  snprintf(p,sizeof p,"%s/shift-saved.ppm",out); write_ppm(p);
  // Finger down on the visible EXIT button (press feedback).
  u=UiState(); u.press_x=kExitBtn.x+kExitBtn.w/2;
  u.press_y=kExitBtn.y+kExitBtn.h/2;
  render_shift(fb,s,0,u);
  snprintf(p,sizeof p,"%s/shift-exit.ppm",out); write_ppm(p);
  // mph + lower shift point on the FULL page.
  u=UiState(); u.set.units=kMph; u.set.shift_rpm=6500;
  render_shift(fb,s,0,u);
  snprintf(p,sizeof p,"%s/shift-mph.ppm",out); write_ppm(p);
  // GEAR and RPM pages.
  u.set=Settings(); u.set.mode=kPageGear; render_shift(fb,s,0,u);
  snprintf(p,sizeof p,"%s/shift-gear.ppm",out); write_ppm(p);
  u.set.mode=kPageRpm; render_shift(fb,s,0,u);
  snprintf(p,sizeof p,"%s/shift-rpm.ppm",out); write_ppm(p);
  // Touch press feedback: finger down on OPTIONS, then on a menu row.
  s=sim_shift(); u=UiState();
  u.press_x=kOptionsBtn.x+80; u.press_y=kOptionsBtn.y+20;
  render_shift(fb,s,0,u);
  snprintf(p,sizeof p,"%s/shift-touch.ppm",out); write_ppm(p);
  u.menu_open=true; u.sel=1;
  { Rect r=menu_row_rect(1); u.press_x=r.x+r.w-60; u.press_y=r.y+25; }
  render_shift(fb,s,0,u);
  snprintf(p,sizeof p,"%s/shift-touch-menu.ppm",out); write_ppm(p);
  // LAUNCH page armed at a standstill (Ready state).
  s=sim_shift(); s.speed.value=0; s.gear.gear=1; s.gear.raw_code=5;
  s.bank[0].rpm.value=2600; s.bank[1].rpm.value=2550;
  u=UiState(); u.set.mode=kPageLaunch;
  launch_feed(u.launch,u.set,true,0,1000);
  launch_toggle(u.launch);
  render_shift(fb,s,1000,u);
  snprintf(p,sizeof p,"%s/shift-launch-ready.ppm",out); write_ppm(p);
  // LAUNCH page after a synthetic run fed through the real state
  // machine (splits + a new best must come from launch_feed itself).
  { static const float prof[][2]={{0,0},{400,18},{900,42},{1400,68},
      {2100,97},{2300,104},{3400,132},{4600,158},{4800,163},
      {6800,196},{7100,203}};
    for(size_t i=0;i<sizeof prof/sizeof prof[0];i++)
      launch_feed(u.launch,u.set,true,prof[i][1],1000+(uint64_t)prof[i][0]); }
  s.speed.value=203; s.gear.gear=4; s.gear.raw_code=8;
  s.bank[0].rpm.value=6400; s.bank[1].rpm.value=6350;
  render_shift(fb,s,8100,u);
  snprintf(p,sizeof p,"%s/shift-launch.ppm",out); write_ppm(p);
  // Finger down on the WARM-UP top tab (press feedback, SHIFT active).
  s=sim_shift(); u=UiState();
  u.press_x=kTopTab[2].x+kTopTab[2].w/2; u.press_y=25;
  render_shift(fb,s,0,u);
  snprintf(p,sizeof p,"%s/shift-topmenu-press.ppm",out); write_ppm(p);
  // WARM-UP page ready (sim temps) and cold.
  s=sim_shift(); u=UiState(); u.set.mode=kPageWarm;
  render_shift(fb,s,0,u);
  snprintf(p,sizeof p,"%s/shift-warmup.ppm",out); write_ppm(p);
  s.bank[0].ch[1].value=38; s.bank[1].ch[1].value=41;
  s.bank[0].ch[2].value=52; s.bank[1].ch[2].value=53;
  s.trans.value=24; s.cd_oil.value=38; s.cd_coolant.value=52;
  render_shift(fb,s,0,u);
  snprintf(p,sizeof p,"%s/shift-warmup-cold.ppm",out); write_ppm(p);
    // Single-DME (Auto-detected: 0x12 present, 0x13 absent): SHIFT
  // large RPM dial, RPM page, WARM-UP single oil/coolant dials.
  // Bank 2 values are poisoned high to prove they never leak in.
  s=sim_shift(); s.dme_presence[1]=kDmeAbsent;
  s.bank[1].rpm.value=7900; s.bank[1].ch[1].value=150;
  s.bank[1].ch[2].value=140;
  u=UiState(); render_shift(fb,s,0,u);
  snprintf(p,sizeof p,"%s/shift-single.ppm",out); write_ppm(p);
  u.set.mode=kPageRpm; render_shift(fb,s,0,u);
  snprintf(p,sizeof p,"%s/shift-single-rpm.ppm",out); write_ppm(p);
  u.set.mode=kPageWarm; render_shift(fb,s,0,u);
  snprintf(p,sizeof p,"%s/shift-single-warmup.ppm",out); write_ppm(p);
  // Options menu with the DME MODE row selected (6 rows fit).
  s=sim_shift(); u=UiState(); u.menu_open=true; u.sel=4; u.editing=true;
  render_shift(fb,s,0,u);
  snprintf(p,sizeof p,"%s/shift-options-dme.ppm",out); write_ppm(p);
  // Controller top-menu focus on LAUNCH tab (tilt up + rotate).
  s=sim_shift(); u=UiState(); ui_top_open(u); ui_top_move(u,1);
  render_shift(fb,s,0,u);
  snprintf(p,sizeof p,"%s/shift-topfocus.ppm",out); write_ppm(p);
  return 0; }
