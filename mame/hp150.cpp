// license:BSD-3-Clause
// copyright-holders:HP-150 emulation project
/*
 * HP-150 release-D bring-up configuration.
 *
 * Reference: HP-150 Technical Reference Manual, May 1984, sections 3 and 4.
 * Original firmware is unmodified. This is a diagnostic prototype, not a
 * working-machine claim. Keyboard MCU commands are HLE (its ROM is unavailable).
 * External printer functions are omitted. Touch/keyboard MCU is HLE.
 */
#include "emu.h"
#include "hp150_alpha.h"
#include "hp150_video.h"
#include "hp150_scroll.h"
#include "hp150_keyboard.h"
#include "hp150_sound.h"
#include "hp150_touch.h"
#include "render.h"
#include "rendlay.h"
#include "uiinput.h"
#include "cpu/i86/i86.h"
#include "machine/pic8259.h"
#include "machine/mm58167.h"
#include "machine/nvram.h"
#include "machine/tms9914.h"
#include "machine/z80sio.h"
#include "video/crt9007.h"
#include "bus/ieee488/ieee488.h"
#include "bus/rs232/rs232.h"
#include "screen.h"
#include "speaker.h"
#include "sound/spkrdev.h"

namespace {
class hp150_state : public driver_device
{
public:
 hp150_state(const machine_config &config, device_type type, const char *tag)
  : driver_device(config,type,tag), m_cpu(*this,"maincpu"), m_pic(*this,"pic"),
    m_speaker(*this,"bell"), m_hpib(*this,"hpib"), m_crtc(*this,"crtc"), m_charrom(*this,"chargen"), m_cmos(*this,"cmos"),
    m_mpsc(*this,"mpsc"), m_serial(*this,"serial%u",1U), m_alpha(*this,"alpha"), m_graphics(*this,"graphics") { }
 void hp150(machine_config &config);
 DECLARE_INPUT_CHANGED_MEMBER(key_changed);
 DECLARE_INPUT_CHANGED_MEMBER(hard_reset);
protected:
 void machine_start() override;
 void machine_reset() override;
private:
 required_device<i8088_cpu_device> m_cpu;
 required_device<upd7201_device> m_mpsc;
 required_device_array<rs232_port_device,2> m_serial;
 emu_timer *m_serial_timer[2]={nullptr,nullptr};
 uint8_t m_serial_control[2]={0,0},m_baud=0,m_serial_divider=0;
 bool m_serial_clock[2]={false,false};
 void baud_w(uint8_t value);
 void serial_control_w(offs_t port,uint8_t value);
 uint8_t serial_control_r(offs_t port);
 void serial_a_clock(int state);
 TIMER_CALLBACK_MEMBER(serial_tick);
 required_device<speaker_sound_device> m_speaker;
 hp150_speaker_control m_sound;
 emu_timer *m_sound_timer=nullptr;
 void update_sound();
 TIMER_CALLBACK_MEMBER(sound_tick);
 required_device<pic8259_device> m_pic;
 required_device<tms9914_device> m_hpib;
 required_device<crt9007_device> m_crtc;
 required_region_ptr<uint8_t> m_charrom;
 uint8_t m_crtc_regs[64]={0};
 required_shared_ptr<uint8_t> m_cmos, m_alpha, m_graphics;
 uint8_t m_led=0xff, m_vatt=0, m_kstatus=0x10, m_kdata[16]={0};
 uint8_t m_kcount=0, m_kindex=0, m_kqual[16]={0};
 bool m_kready=false,m_kinterrupt=false;
 uint32_t m_touch_columns=0,m_touch_rows=0;
 int m_touch_col=-1,m_touch_row=-1;
 uint8_t m_touch_bad[2]={0xff,0xff};
 void touch_diagnostics();
 emu_timer *m_touch_timer=nullptr;
 std::vector<layout_view *> m_touch_views;
 void bind_touch_views();
 void touch_pointer(layout_view &view,float x,float y,uint32_t buttons);
 void release_touch();
 void publish_controller();
 TIMER_CALLBACK_MEMBER(scan_touchscreen);
 bool m_scanning=false, m_hard_reset_enabled=true, m_kirq_pending=false;
 hp150_keyboard_scan m_keyboard;
 emu_timer *m_keyscan_timer=nullptr;
 TIMER_CALLBACK_MEMBER(scan_keyboard);
 void mem_map(address_map &map);
 void io_map(address_map &map);
 uint8_t gpib_r(offs_t offset);
 void gpib_w(offs_t offset,uint8_t value);
 uint8_t keyboard_r(offs_t offset);
 void keyboard_w(offs_t offset,uint8_t value);
 uint32_t screen_update(screen_device &screen,bitmap_rgb32 &bitmap,const rectangle &cliprect);
};

// TRM 3-51..54 and 4-12..14. The two baud-generator outputs are
// independent. Rates below are nominal x16 clocks (the scan has OCR errors).
static constexpr unsigned serial_rates[16]={50,75,110,134,150,300,600,1200,1800,2000,2400,3600,4800,7200,9600,19200};
void hp150_state::baud_w(uint8_t value)
{
 m_baud=value;
 for(unsigned port=0;port<2;port++){
  const unsigned code=(value>>(port*4))&15;
  const unsigned hz=code==3 ? 2152 : serial_rates[code]*16;
  m_serial_timer[port]->adjust(attotime::from_hz(hz*2),port,attotime::from_hz(hz*2));
 }
}
void hp150_state::serial_a_clock(int state)
{
 m_mpsc->rxca_w(state);m_mpsc->txca_w(state);
 m_serial[0]->write_etc(state); // HP TT pin 24
}
TIMER_CALLBACK_MEMBER(hp150_state::serial_tick)
{
 const unsigned port=param;
 m_serial_clock[port]=!m_serial_clock[port];
 if(port){m_mpsc->rxtxcb_w(m_serial_clock[1]);return;}
 if(m_serial_clock[0])m_serial_divider=(m_serial_divider+1)&15;
 switch(m_serial_control[0]>>6){
 case 0: serial_a_clock(m_serial_clock[0]);break;
 case 1: serial_a_clock(BIT(m_serial_divider,3));break;
 default: break; // external receive/send timing enters through the connector
 }
}
uint8_t hp150_state::serial_control_r(offs_t port)
{
 auto &connector=*m_serial[port];
 // Fixed bit 4 identifies the installed Port 1 datacomm PCA. MTST is clear.
 return 0x10 | (connector.dsr_r()<<3) | (connector.si_r()<<1) | connector.ri_r();
}
void hp150_state::serial_control_w(offs_t port,uint8_t value)
{
 m_serial_control[port]=value;
 m_serial[port]->write_spds(BIT(value,0));
 // OCD2 (pin 19) has no separate output in MAME's generic RS232 interface.
 if(!port){
  if(value&0x80){m_mpsc->rxca_w(m_serial[0]->rxc_r());m_mpsc->txca_w(m_serial[0]->txc_r());}
  else serial_a_clock((value&0x40)?BIT(m_serial_divider,3):m_serial_clock[0]);
 }
}

// HP wiring permutes the 9914 register-select pins; it is not an 8-port
// identity mapping. Manual 4-14. R5's address-switch read is separate below.
static constexpr uint8_t hpib_reg[8]={1,5,3,7,0,4,2,6};
uint8_t hp150_state::gpib_r(offs_t offset)
{
 if(offset==5)return 21; // host address switches; actual switch default to verify
 return m_hpib->read(hpib_reg[offset]);
}
void hp150_state::gpib_w(offs_t offset,uint8_t value)
{
 m_hpib->write(hpib_reg[offset],value);
}

void hp150_state::update_sound()
{
 m_speaker->level_w(m_sound.level);
 if(m_sound.mode){
  const auto now=machine().time().as_ticks(1000000);
  m_sound_timer->adjust(attotime::from_usec(std::max<std::int64_t>(1,m_sound.due()-now)));
 }else m_sound_timer->adjust(attotime::never);
}
TIMER_CALLBACK_MEMBER(hp150_state::sound_tick)
{
 m_sound.advance(machine().time().as_ticks(1000000));update_sound();
}

// Documented 8041 host interface, TRM 3-45..3-49. Host key events
// use the physical addresses in the TRM 7-29 keycode table.
// Self-test/identify/blocked-pair replies are HLE, not MCU ROM execution.
uint8_t hp150_state::keyboard_r(offs_t offset)
{
 if(offset)return m_kstatus | (m_kready ? 1 : 0);
 if(!m_kready)return 0xff;
 const uint8_t result=m_kdata[m_kindex];
 if(!machine().side_effects_disabled()){
  ++m_kindex;--m_kcount;m_kready=false;
  // Polled diagnostics are not gated by interrupt acknowledgement.
  if(!m_kinterrupt)publish_controller();
 }
 return result;
}
void hp150_state::publish_controller()
{
 if(m_kready||m_kirq_pending||!m_kcount)return;
 m_kstatus=m_kqual[m_kindex];m_kready=true;
 if(m_kinterrupt){m_kirq_pending=true;m_pic->ir3_w(1);}
}

void hp150_state::keyboard_w(offs_t offset,uint8_t value)
{
 if(!offset){logerror("KBD undocumented data write %02X\n",value);return;}
 logerror("KBD command %02X at %s\n",value,machine().describe_context());
 if(m_sound.command(value,machine().time().as_ticks(1000000)))update_sound();
 if(value==0x10){m_pic->ir3_w(0);m_kirq_pending=false;return;}
 if(value==0x20||value==0x25||value==0x21||value==0x26||value==0x60){
  m_kstatus=0;m_kindex=0;m_kcount=0;m_kirq_pending=false;m_kready=false;m_kinterrupt=false;m_pic->ir3_w(0);
 }
 if(value==0x20||value==0x25){
  m_sound.reset();update_sound();
  m_hard_reset_enabled=true;m_keyboard.initialize();m_touch_col=m_touch_row=-1;touch_diagnostics();
 }
 switch(value){
 case 0x20:m_kstatus=0x20;m_scanning=false;m_pic->ir3_w(0);m_cpu->pulse_input_line(INPUT_LINE_NMI,attotime::zero);break;
 case 0x25:m_kstatus=0x20;m_scanning=false;m_pic->ir3_w(0);break;
 case 0x24:m_scanning=true;break;
 case 0x28:m_keyboard.stop_repeat();break;
 case 0x2a:m_hard_reset_enabled=false;break;
 case 0x2b:m_hard_reset_enabled=true;break;
 case 0x21:m_kqual[0]=(ioport("TOUCH_CONFIG")->read()&3) ? 0 : 0xf0;m_kdata[0]=0x7f;m_kcount=1;m_kinterrupt=true;publish_controller();break;
 case 0x26:m_kqual[0]=0;m_kdata[0]=0xf9;m_kcount=1;publish_controller();break;
 case 0x60:m_kqual[0]=m_kqual[1]=0;m_kdata[0]=m_touch_bad[0];m_kdata[1]=m_touch_bad[1];m_kcount=2;publish_controller();break;
 default:break; // Sound commands do not produce host reply bytes.
 }
}

INPUT_CHANGED_MEMBER(hp150_state::key_changed)
{
 // A switch has a physical state even while host scanning is disabled.
 m_keyboard.set_key(param,bool(newval));
 logerror("KEY_EVENT %02X %s\n",param,newval?"down":"up");
}

TIMER_CALLBACK_MEMBER(hp150_state::scan_keyboard)
{
 // TRM 3-37, 3-49: scan counter, one-byte output buffer, pause on
 // unread output. Also wait for command 10h to release the interrupt.
 // 200 us is nominal (~5 kHz); exact nonperiodic 8041 timing is unknown.
 publish_controller();
 // Only the initial delay is documented. The following cadence is explicitly
 // an HLE approximation; it is independent of the Linux host's typematic rate.
 static constexpr uint32_t intervals[4]={100000,50000,33333,0};
 const auto scan=m_keyboard.address;
 const bool new_make=m_keyboard.keys[scan]&&!m_keyboard.reported[scan];
 const int report=m_keyboard.next(machine().time().as_ticks(1000000),m_scanning,
                                 m_kcount||m_kirq_pending,
                                 intervals[ioport("KEYBOARD_CONFIG")->read()&3]);
 if(report<0)return;
 if(new_make&&report==scan){m_sound.click(machine().time().as_ticks(1000000));update_sound();}
 m_kdata[0]=report;
 m_kindex=0;m_kcount=1;m_kqual[0]=0;m_kinterrupt=true;publish_controller();
 logerror("KEY_REPORT %02X\n",m_kdata[0]);
}

INPUT_CHANGED_MEMBER(hp150_state::hard_reset)
{
 if(!newval||!m_hard_reset_enabled)return;
 // TRM 3-18: Ctrl+Shift+Reset from the 8041 drives the 8088 NMI,
 // not the external drive's power-on reset.
 m_kstatus=0x20;m_scanning=false;m_kcount=0;m_kindex=0;m_kirq_pending=false;m_kready=false;m_touch_col=m_touch_row=-1;release_touch();m_pic->ir3_w(0);
 m_keyboard.initialize();m_sound.reset();update_sound();
 m_cpu->pulse_input_line(INPUT_LINE_NMI,attotime::zero);
 logerror("KEYBOARD_HARD_RESET_NMI\n");
}

// MAME supplies aspect-correct, normalized layout coordinates. Bind each view
// when selected; screen-item bounds exclude drive panels/artwork/letterboxing.
void hp150_state::bind_touch_views()
{
 for(auto &target:machine().render().targets()){
  if(target.hidden())continue;
  auto &view=target.current_view();
  if(std::find(m_touch_views.begin(),m_touch_views.end(),&view)!=m_touch_views.end())continue;
  m_touch_views.push_back(&view);
  view.set_pointer_updated_callback(layout_view::pointer_updated_delegate(
   [this,&view](osd::ui_event_handler::pointer,u16 id,u16,float x,float y,u32 buttons,u32,u32,s16){
    if(!id)touch_pointer(view,x,y,buttons);
   }));
  view.set_pointer_left_callback(layout_view::pointer_left_delegate(
   [this](osd::ui_event_handler::pointer,u16 id,u16,float,float,u32,s16){if(!id)release_touch();}));
  view.set_pointer_aborted_callback(layout_view::pointer_left_delegate(
   [this](osd::ui_event_handler::pointer,u16 id,u16,float,float,u32,s16){if(!id)release_touch();}));
  view.set_forget_pointers_callback(layout_view::forget_pointers_delegate([this](){release_touch();}));
  view.set_show_pointers(true);view.set_hide_inactive_pointers(false);
 }
}
void hp150_state::touch_diagnostics()
{
 // Record blocked beam addresses at initialization, not at command 60h.
 const uint32_t faults=ioport("TOUCH_CONFIG")->read();
 const uint32_t columns=m_touch_columns | ((faults&4)?1U<<5:0);
 const uint32_t rows=m_touch_rows | ((faults&8)?1U:0);
 m_touch_bad[0]=m_touch_bad[1]=0xff;
 unsigned n=0;
 for(unsigned i=0;i<36 && n<2;i++){
  if((i<21 && (columns&(1U<<i))) || (i>=22 && (rows&(1U<<(i-22)))))m_touch_bad[n++]=i;
 }
}
void hp150_state::release_touch()
{
 m_touch_columns=m_touch_rows=0;
}
void hp150_state::touch_pointer(layout_view &view,float x,float y,uint32_t buttons)
{
 release_touch();
 if(!(buttons&1))return;
 for(auto &ref:view.visible_screen_items()){
  auto &item=ref.get();
  if(!item.screen()||std::string_view(item.screen()->tag())!=":screen")continue;
  const auto b=item.bounds();
  float sx=(x-b.x0)/(b.x1-b.x0),sy=(y-b.y0)/(b.y1-b.y0);
  if(item.orientation()&ORIENTATION_SWAP_XY)std::swap(sx,sy);
  if(item.orientation()&ORIENTATION_FLIP_X)sx=1-sx;
  if(item.orientation()&ORIENTATION_FLIP_Y)sy=1-sy;
  hp150_touch::pointer_beams(sx,sy,m_touch_columns,m_touch_rows);
  return;
 }
}
TIMER_CALLBACK_MEMBER(hp150_state::scan_touchscreen)
{
 bind_touch_views();
 if(!machine().ui_input().focused_target())release_touch();
 if(!m_scanning||m_kcount||m_kirq_pending||(ioport("TOUCH_CONFIG")->read()&3))return;
 const auto faults=ioport("TOUCH_CONFIG")->read();
 const int col=hp150_touch::midpoint(m_touch_columns | ((faults&4)?1U<<5:0),21);
 const int row=hp150_touch::midpoint(m_touch_rows | ((faults&8)?1U:0),14);
 // Invalid/multiple objects are ignored. Explicit clear scans release a hit.
 if(col==-2||row==-2||(col<0)!=(row<0))return;
 if(col==m_touch_col&&row==m_touch_row)return;
 m_touch_col=col;m_touch_row=row;
 m_kindex=0;m_kinterrupt=true;
 if(col<0){m_kdata[0]=0;m_kqual[0]=0x30;m_kcount=1;}
 else{m_kdata[0]=row;m_kqual[0]=0x40;m_kdata[1]=col;m_kqual[1]=0x50;m_kcount=2;}
 publish_controller();
 logerror("TOUCH_REPORT row=%d col=%d\n",row,col);
}

void hp150_state::mem_map(address_map &map)
{
 map(0x00000,0x3ffff).ram(); // 256 KiB onboard
 // Optional 384 KiB expansion, contiguous through 640 KiB (TRM 4-2).
 // This occupies slot-1's reserved window in the fully expanded system.
 map(0x40000,0x9ffff).ram();
 map(0xb0000,0xb7fff).rom().region("maincpu",0xb0000);
 map(0xb8000,0xb8000).lrw8(NAME([this](){return m_led;}),NAME([this](uint8_t value){
  m_led=value;logerror("STATUS_LED %02X at %s\n",value,machine().describe_context());}));
 map(0xbc000,0xbc0ff).ram().lw8(NAME([this](offs_t offset,uint8_t value){m_cmos[offset]=0xf0|(value&15);})).share("cmos");
 map(0xc0000,0xc7fff).mirror(0x08000).ram().share("graphics");
 map(0xd0000,0xd2fff).mirror(0x0c000).ram().share("alpha");
 // ROM U61:6B68 reads cursor registers at D3030/D3032; the manual
 // also specifies D3070/D3072. Alias the low read bank to the existing
 // 9007 read registers, retaining actual register readback and IRQ effects.
 map(0xd3000,0xd30ff).mirror(0x0cf00).lrw8(NAME([this](offs_t offset){uint8_t reg=(offset>>1)&63; if(reg>=0x18&&reg<=0x1c)reg|=0x20; return m_crtc->read(reg);}),
  NAME([this](offs_t offset,uint8_t value){
   if(offset==0xbe)m_vatt=value;
   else {m_crtc_regs[(offset>>1)&63]=value;m_crtc->write((offset>>1)&63,value);}
  }));
 map(0xe0000,0xfffff).rom().region("maincpu",0xe0000);
}
void hp150_state::io_map(address_map &map)
{
 map.global_mask(0xff);
 map(0x00,0x03).rw("mpsc",FUNC(upd7201_device::ba_cd_r),FUNC(upd7201_device::ba_cd_w));
 map(0x04,0x0b).rw(FUNC(hp150_state::gpib_r),FUNC(hp150_state::gpib_w));
 map(0x0c,0x0c).w(FUNC(hp150_state::baud_w));
 map(0x10,0x11).rw(m_pic,FUNC(pic8259_device::read),FUNC(pic8259_device::write));
 map(0x14,0x14).lrw8(NAME([this](){return serial_control_r(0);}),NAME([this](uint8_t value){serial_control_w(0,value);}));
 map(0x16,0x16).lrw8(NAME([this](){return serial_control_r(1);}),NAME([this](uint8_t value){serial_control_w(1,value);}));
 map(0x18,0x19).rw(FUNC(hp150_state::keyboard_r),FUNC(hp150_state::keyboard_w));
 map(0x30,0x30).lr8(NAME([](){return 0x00;})).nopw();
 map(0x40,0x5f).rw("rtc",FUNC(mm58167_device::read),FUNC(mm58167_device::write));
}
uint32_t hp150_state::screen_update(screen_device &screen,bitmap_rgb32 &bitmap,const rectangle &cliprect)
{
 bitmap.fill(rgb_t::black(),cliprect);
 const rgb_t bright(0,255,0),half(0,127,0);
 // TRM 7-18..7-20: 64 bytes/scanline, low bit is leftmost, one is ink.
 if(m_vatt&1){
  for(int y=0;y<390;y++)for(int x=0;x<512;x++)if(BIT(m_graphics[y*64+x/8],x&7)){
   for(int dx=0;dx<3;dx++)if(cliprect.contains(x*3+dx,y))bitmap.pix(y,x*3+dx)=bright;
  }
 }
 if(!(m_vatt&0x10))return 0;
 // TRM 7-11..7-14: pointer low/high bytes are in separate words.
 const unsigned table=(m_crtc_regs[12]|((m_crtc_regs[13]&0x3f)<<8))*2;
 const unsigned rows=std::min<unsigned>(m_crtc_regs[7]+1,27);
 const unsigned columns=std::min<unsigned>(m_crtc_regs[1]+1,80);
 for(unsigned row=0;row<rows+unsigned(hp150_scroll_active(m_crtc_regs));row++){
  const hp150_row_span span=hp150_scroll_span(m_crtc_regs,row);
  const unsigned p=table+row*4;
  if(p+2>=0x3000)continue;
  const unsigned origin=(m_alpha[p]|(m_alpha[p+2]<<8))*2;
  bool end_of_line=false;
  for(unsigned col=0;col<columns;col++){
   unsigned pos=origin+col*2;if(pos+1>=0x3000)break;
   const uint8_t ch=m_alpha[pos];
   end_of_line=end_of_line||bool(ch&0x80);
   if(end_of_line){
    // Empty tails need no glyph work; only visit a possible cursor cell.
    if(row!=m_crtc_regs[0x18]||m_crtc_regs[0x19]>=columns||col>m_crtc_regs[0x19])break;
    if(col<m_crtc_regs[0x19])continue;
   }
   // EOL blanks the character stream, not the independently generated cursor.
   // Ignore stale attributes after EOL while still visiting the cursor cell.
   const uint8_t attr=end_of_line ? 0 : m_alpha[pos+1];
   // Figure A-8: SV, HB, UL, IV, BL, CA10..8 in attribute bits 7..0.
   const bool visible=!end_of_line&&!(attr&0x80)&&!((attr&8)&&(m_vatt&8));
   const bool inverse=attr&0x10;
   const bool cursor=row==m_crtc_regs[0x18]&&col==m_crtc_regs[0x19]&&!(m_vatt&4);
   for(int sy=span.first;sy<span.last;sy++){
    if(sy>=16)continue; // Character ROM has sixteen scanline addresses.
    // U513 line-draw bank uses D7 as ink and copies the final dot.
    const uint8_t dots=m_charrom[(attr&7)*0x800+(ch&127)*16+sy];
    for(unsigned sx=0;sx<18;sx++){
     bool ink=false;
     if(visible){
      ink=hp150_alpha_ink(dots,attr&7,sx);
     }
     if((attr&0x20)&&sy==12)ink=true;
     const int x=51+int(col)*18+sx,y=span.y+sy;
     if(cliprect.contains(x,y)){
      // Figure A-8 inverts and dims the combined stream, not just the glyph.
      // A blob cursor toggles inverse selection; retain the existing solid
      // two-scan-line cursor behavior for the underline shape.
      const bool invert=inverse^(cursor&&bool(m_vatt&2));
      unsigned level=hp150_video_level(bitmap.pix(y,x)!=rgb_t::black(),ink,invert,attr&0x40);
      if(cursor&&!(m_vatt&2)&&sy>=12)level=(attr&0x40)?1:2;
      bitmap.pix(y,x)=level==2?bright:level==1?half:rgb_t::black();
     }
    }
   }
  }
 }

 return 0;
}
void hp150_state::machine_start()
{
 m_sound_timer=timer_alloc(FUNC(hp150_state::sound_tick),this);
 save_item(NAME(m_sound.keyclick));save_item(NAME(m_sound.level));save_item(NAME(m_sound.mode));
 save_item(NAME(m_sound.deadline));save_item(NAME(m_sound.next_edge));save_item(NAME(m_sound.half_period));
 for(unsigned port=0;port<2;port++)m_serial_timer[port]=timer_alloc(FUNC(hp150_state::serial_tick),this);
 save_item(NAME(m_serial_control));save_item(NAME(m_baud));save_item(NAME(m_serial_divider));save_item(NAME(m_serial_clock));
 m_touch_timer=timer_alloc(FUNC(hp150_state::scan_touchscreen),this);
 m_touch_timer->adjust(attotime::from_usec(51800),0,attotime::from_usec(51800));
 bind_touch_views();
 save_item(NAME(m_touch_columns));save_item(NAME(m_touch_rows));
 save_item(NAME(m_touch_col));save_item(NAME(m_touch_row));save_item(NAME(m_touch_bad));
 save_item(NAME(m_kqual));save_item(NAME(m_kready));save_item(NAME(m_kinterrupt));
 m_keyscan_timer=timer_alloc(FUNC(hp150_state::scan_keyboard),this);
 m_keyscan_timer->adjust(attotime::from_usec(200),0,attotime::from_usec(200));
 save_item(NAME(m_keyboard.keys));save_item(NAME(m_keyboard.reported));save_item(NAME(m_keyboard.address));
 save_item(NAME(m_keyboard.repeat_key));save_item(NAME(m_keyboard.repeat_due));
 save_item(NAME(m_hard_reset_enabled));save_item(NAME(m_kirq_pending));
 save_item(NAME(m_crtc_regs));save_item(NAME(m_led));save_item(NAME(m_vatt));save_item(NAME(m_kstatus));
 save_item(NAME(m_scanning));save_item(NAME(m_kdata));save_item(NAME(m_kcount));save_item(NAME(m_kindex));
}
void hp150_state::machine_reset()
{
 m_serial_control[0]=m_serial_control[1]=0;m_serial_divider=0;
 m_serial_clock[0]=m_serial_clock[1]=false;baud_w(0);
 m_led=0xff;m_vatt=0;m_kstatus=0x10;m_kcount=0;m_kindex=0;m_scanning=false;
 m_hard_reset_enabled=true;m_kirq_pending=false;
 m_kready=false;m_kinterrupt=false;m_touch_col=m_touch_row=-1;release_touch();touch_diagnostics();m_pic->ir3_w(0);
 m_keyboard.initialize();m_sound.reset();update_sound();
 // IR2 is physically tied high; firmware enables it to schedule lower-level
 // video tasks. Manual 3-19. A software-only replacement would hide this.
 m_pic->ir2_w(1);
}
void hp150_state::hp150(machine_config &config)
{
 SPEAKER(config,"mono").front_center();
 SPEAKER_SOUND(config,m_speaker).add_route(ALL_OUTPUTS,"mono",0.35);
 I8088(config,m_cpu,24_MHz_XTAL/3);
 m_cpu->set_addrmap(AS_PROGRAM,&hp150_state::mem_map);
 m_cpu->set_addrmap(AS_IO,&hp150_state::io_map);
 m_cpu->set_irq_acknowledge_callback(m_pic,FUNC(pic8259_device::inta_cb));
 PIC8259(config,m_pic);
 m_pic->out_int_callback().set_inputline(m_cpu,INPUT_LINE_IRQ0);
 MM58167(config,"rtc",32.768_kHz_XTAL).irq().set(m_pic,FUNC(pic8259_device::ir7_w));
 UPD7201(config,m_mpsc,24_MHz_XTAL/6).out_int_callback().set(m_pic,FUNC(pic8259_device::ir1_w));
 for(unsigned port=0;port<2;port++)RS232_PORT(config,m_serial[port],default_rs232_devices,nullptr);
 m_mpsc->out_txda_callback().set(m_serial[0],FUNC(rs232_port_device::write_txd));
 m_mpsc->out_txdb_callback().set(m_serial[1],FUNC(rs232_port_device::write_txd));
 m_mpsc->out_dtra_callback().set(m_serial[0],FUNC(rs232_port_device::write_dtr));
 m_mpsc->out_dtrb_callback().set(m_serial[1],FUNC(rs232_port_device::write_dtr));
 m_mpsc->out_rtsa_callback().set(m_serial[0],FUNC(rs232_port_device::write_rts));
 m_mpsc->out_rtsb_callback().set(m_serial[1],FUNC(rs232_port_device::write_rts));
 m_serial[0]->rxd_handler().set(m_mpsc,FUNC(upd7201_device::rxa_w));
 m_serial[1]->rxd_handler().set(m_mpsc,FUNC(upd7201_device::rxb_w));
 m_serial[0]->cts_handler().set(m_mpsc,FUNC(upd7201_device::ctsa_w));
 m_serial[1]->cts_handler().set(m_mpsc,FUNC(upd7201_device::ctsb_w));
 m_serial[0]->dcd_handler().set(m_mpsc,FUNC(upd7201_device::dcda_w));
 m_serial[1]->dcd_handler().set(m_mpsc,FUNC(upd7201_device::dcdb_w));
 m_serial[0]->rxc_handler().set([this](int state){if(m_serial_control[0]&0x80)m_mpsc->rxca_w(state);});
 m_serial[0]->txc_handler().set([this](int state){if(m_serial_control[0]&0x80){m_mpsc->txca_w(state);m_serial[0]->write_etc(state);}});
 NVRAM(config,"cmos",nvram_device::DEFAULT_ALL_1);
 TMS9914(config,m_hpib,24_MHz_XTAL/6);
 m_hpib->int_write_cb().set(m_pic,FUNC(pic8259_device::ir5_w));
 m_hpib->dio_read_cb().set(IEEE488_TAG,FUNC(ieee488_device::dio_r));
 m_hpib->dio_write_cb().set(IEEE488_TAG,FUNC(ieee488_device::host_dio_w));
 m_hpib->eoi_write_cb().set(IEEE488_TAG,FUNC(ieee488_device::host_eoi_w));
 m_hpib->dav_write_cb().set(IEEE488_TAG,FUNC(ieee488_device::host_dav_w));
 m_hpib->nrfd_write_cb().set(IEEE488_TAG,FUNC(ieee488_device::host_nrfd_w));
 m_hpib->ndac_write_cb().set(IEEE488_TAG,FUNC(ieee488_device::host_ndac_w));
 m_hpib->ifc_write_cb().set(IEEE488_TAG,FUNC(ieee488_device::host_ifc_w));
 m_hpib->srq_write_cb().set(IEEE488_TAG,FUNC(ieee488_device::host_srq_w));
 m_hpib->atn_write_cb().set(IEEE488_TAG,FUNC(ieee488_device::host_atn_w));
 m_hpib->ren_write_cb().set(IEEE488_TAG,FUNC(ieee488_device::host_ren_w));
 ieee488_device &bus(IEEE488(config,IEEE488_TAG));
 bus.eoi_callback().set(m_hpib,FUNC(tms9914_device::eoi_w));
 bus.dav_callback().set(m_hpib,FUNC(tms9914_device::dav_w));
 bus.nrfd_callback().set(m_hpib,FUNC(tms9914_device::nrfd_w));
 bus.ndac_callback().set(m_hpib,FUNC(tms9914_device::ndac_w));
 bus.ifc_callback().set(m_hpib,FUNC(tms9914_device::ifc_w));
 bus.srq_callback().set(m_hpib,FUNC(tms9914_device::srq_w));
 bus.atn_callback().set(m_hpib,FUNC(tms9914_device::atn_w));
 bus.ren_callback().set(m_hpib,FUNC(tms9914_device::ren_w));
 IEEE488_SLOT(config,"drive",0,hp_ieee488_devices,"hp9122c");
 screen_device &screen(SCREEN(config,"screen",SCREEN_TYPE_RASTER));
 // Two samples per alpha dot preserve the character ROM's half-dot shifts.
 screen.set_raw(51'543'000,2070,0,1536,415,0,390);
 screen.set_physical_aspect(4,3);
 screen.set_screen_update(FUNC(hp150_state::screen_update));
 CRT9007(config,m_crtc,25'771'500/9);
 m_crtc->set_character_width(18);m_crtc->set_screen("screen");
 m_crtc->int_callback().set(m_pic,FUNC(pic8259_device::ir0_w));
}
static INPUT_PORTS_START(hp150)
 PORT_START("KEYBOARD_CONFIG")
 PORT_CONFNAME(0x03,1,"Keyboard repeat interval (HLE approximation)")
 PORT_CONFSETTING(0,"100 ms (10 per second)")
 PORT_CONFSETTING(1,"50 ms (20 per second)")
 PORT_CONFSETTING(2,"33.333 ms (30 per second)")
 PORT_CONFSETTING(3,"Disabled")
 PORT_START("TOUCH_CONFIG")
 PORT_CONFNAME(0x03,0,"Touchscreen bezel")
 PORT_CONFSETTING(0,"Connected")
 PORT_CONFSETTING(1,"Disconnected")
 PORT_CONFSETTING(2,"Synchronization fault")
 PORT_CONFNAME(0x0c,0,"Touchscreen beam fault (diagnostic)")
 PORT_CONFSETTING(0,"None")
 PORT_CONFSETTING(4,"Column beam 5 blocked")
 PORT_CONFSETTING(8,"Row beam 22 blocked")
 PORT_CONFSETTING(12,"Beams 5 and 22 blocked")
 PORT_START("KEYS")
 PORT_BIT(0x001,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Return") PORT_CODE(KEYCODE_ENTER) PORT_CHAR(13) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x23)
 PORT_BIT(0x002,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("F1") PORT_CODE(KEYCODE_F1) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x3d)
 PORT_BIT(0x004,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("F2") PORT_CODE(KEYCODE_F2) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x3e)
 PORT_BIT(0x008,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("F3") PORT_CODE(KEYCODE_F3) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x3f)
 PORT_BIT(0x010,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("F4") PORT_CODE(KEYCODE_F4) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x38)
 PORT_BIT(0x020,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("F5") PORT_CODE(KEYCODE_F5) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x0e)
 PORT_BIT(0x040,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("F6") PORT_CODE(KEYCODE_F6) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x0d)
 PORT_BIT(0x080,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("F7") PORT_CODE(KEYCODE_F7) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x0c)
 PORT_BIT(0x100,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("F8") PORT_CODE(KEYCODE_F8) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x0b)
 PORT_BIT(0x200,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Space") PORT_CODE(KEYCODE_SPACE) PORT_CHAR(' ') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x37)
 PORT_BIT(0x400,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Ctrl+Shift+Reset") PORT_CODE(KEYCODE_F12) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::hard_reset),0)
 PORT_START("TEXT")
 PORT_BIT(0x00000001U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("A") PORT_CODE(KEYCODE_A) PORT_CHAR('a') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x53)
 PORT_BIT(0x00000002U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("B") PORT_CODE(KEYCODE_B) PORT_CHAR('b') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x77)
 PORT_BIT(0x00000004U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("C") PORT_CODE(KEYCODE_C) PORT_CHAR('c') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x75)
 PORT_BIT(0x00000008U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("D") PORT_CODE(KEYCODE_D) PORT_CHAR('d') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x55)
 PORT_BIT(0x00000010U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("E") PORT_CODE(KEYCODE_E) PORT_CHAR('e') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x4c)
 PORT_BIT(0x00000020U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("F") PORT_CODE(KEYCODE_F) PORT_CHAR('f') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x56)
 PORT_BIT(0x00000040U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("G") PORT_CODE(KEYCODE_G) PORT_CHAR('g') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x39)
 PORT_BIT(0x00000080U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("H") PORT_CODE(KEYCODE_H) PORT_CHAR('h') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x50)
 PORT_BIT(0x00000100U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("I") PORT_CODE(KEYCODE_I) PORT_CHAR('i') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x18)
 PORT_BIT(0x00000200U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("J") PORT_CODE(KEYCODE_J) PORT_CHAR('j') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x20)
 PORT_BIT(0x00000400U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("K") PORT_CODE(KEYCODE_K) PORT_CHAR('k') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x27)
 PORT_BIT(0x00000800U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("L") PORT_CODE(KEYCODE_L) PORT_CHAR('l') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x26)
 PORT_BIT(0x00001000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("M") PORT_CODE(KEYCODE_M) PORT_CHAR('m') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x28)
 PORT_BIT(0x00002000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("N") PORT_CODE(KEYCODE_N) PORT_CHAR('n') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x70)
 PORT_BIT(0x00004000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("O") PORT_CODE(KEYCODE_O) PORT_CHAR('o') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x1f)
 PORT_BIT(0x00008000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("P") PORT_CODE(KEYCODE_P) PORT_CHAR('p') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x1e)
 PORT_BIT(0x00010000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Q") PORT_CODE(KEYCODE_Q) PORT_CHAR('q') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x4a)
 PORT_BIT(0x00020000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("R") PORT_CODE(KEYCODE_R) PORT_CHAR('r') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x4d)
 PORT_BIT(0x00040000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("S") PORT_CODE(KEYCODE_S) PORT_CHAR('s') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x54)
 PORT_BIT(0x00080000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("T") PORT_CODE(KEYCODE_T) PORT_CHAR('t') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x4e)
 PORT_BIT(0x00100000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("U") PORT_CODE(KEYCODE_U) PORT_CHAR('u') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x48)
 PORT_BIT(0x00200000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("V") PORT_CODE(KEYCODE_V) PORT_CHAR('v') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x76)
 PORT_BIT(0x00400000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("W") PORT_CODE(KEYCODE_W) PORT_CHAR('w') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x4b)
 PORT_BIT(0x00800000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("X") PORT_CODE(KEYCODE_X) PORT_CHAR('x') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x74)
 PORT_BIT(0x01000000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Y") PORT_CODE(KEYCODE_Y) PORT_CHAR('y') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x4f)
 PORT_BIT(0x02000000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Z") PORT_CODE(KEYCODE_Z) PORT_CHAR('z') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x73)
 PORT_BIT(0x04000000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME(".") PORT_CODE(KEYCODE_STOP) PORT_CHAR('.') PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x2e)
// Physical addresses: TRM 7-29..7-31, cross-checked against Figure A-2.
 PORT_START("EDIT0")
 PORT_BIT(0x00000001U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Backspace") PORT_CODE(KEYCODE_BACKSPACE) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x13)
 PORT_BIT(0x00000002U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Left") PORT_CODE(KEYCODE_LEFT) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x33)
 PORT_BIT(0x00000004U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Right") PORT_CODE(KEYCODE_RIGHT) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x31)
 PORT_BIT(0x00000008U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Up") PORT_CODE(KEYCODE_UP) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x2a)
 PORT_BIT(0x00000010U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Down") PORT_CODE(KEYCODE_DOWN) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x32)
 PORT_BIT(0x00000020U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Tab") PORT_CODE(KEYCODE_TAB) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x49)
 PORT_BIT(0x00000040U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Esc / DEL") PORT_CODE(KEYCODE_ESC) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x71)
 PORT_BIT(0x00000080U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Delete Char") PORT_CODE(KEYCODE_DEL) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x19)
 PORT_BIT(0x00000100U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Insert Char") PORT_CODE(KEYCODE_INSERT) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x1a)
 PORT_BIT(0x00000200U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Home") PORT_CODE(KEYCODE_HOME) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x22)
 PORT_BIT(0x00000400U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Prev") PORT_CODE(KEYCODE_PGUP) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x21)
 PORT_BIT(0x00000800U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Next") PORT_CODE(KEYCODE_PGDN) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x29)
 PORT_BIT(0x00001000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Select") PORT_CODE(KEYCODE_END) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x2b)
 PORT_BIT(0x00002000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Left Shift") PORT_CODE(KEYCODE_LSHIFT) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x41)
 PORT_BIT(0x00004000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Right Shift") PORT_CODE(KEYCODE_RSHIFT) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x42)
 PORT_BIT(0x00008000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("CTRL") PORT_CODE(KEYCODE_LCONTROL) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x3b)
 PORT_BIT(0x00010000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Caps") PORT_CODE(KEYCODE_CAPSLOCK) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x43)
 PORT_BIT(0x00020000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Left Extend Char") PORT_CODE(KEYCODE_LALT) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x36)
 PORT_BIT(0x00040000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Right Extend Char") PORT_CODE(KEYCODE_RALT) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x35)
 PORT_BIT(0x00080000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Menu") PORT_CODE(KEYCODE_F9) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x08)
 PORT_BIT(0x00100000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("System / User") PORT_CODE(KEYCODE_F10) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x0f)
 PORT_BIT(0x00200000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Reset / Break") PORT_CODE(KEYCODE_F11) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x57)
 PORT_BIT(0x00400000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Stop") PORT_CODE(KEYCODE_PAUSE) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x3a)
 PORT_BIT(0x00800000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Clear Line") PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x09)
 PORT_BIT(0x01000000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Clear Display") PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x0a)
 PORT_BIT(0x02000000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Insert Line") PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x12)
 PORT_BIT(0x04000000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Delete Line") PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x11)
 PORT_BIT(0x08000000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("0") PORT_CODE(KEYCODE_0) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x16)
 PORT_BIT(0x10000000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("1") PORT_CODE(KEYCODE_1) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x2c)
 PORT_BIT(0x20000000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("2") PORT_CODE(KEYCODE_2) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x51)
 PORT_BIT(0x40000000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("3") PORT_CODE(KEYCODE_3) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x44)
 PORT_BIT(0x80000000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("4") PORT_CODE(KEYCODE_4) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x45)
 PORT_START("EDIT1")
 PORT_BIT(0x00000001U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("5") PORT_CODE(KEYCODE_5) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x46)
 PORT_BIT(0x00000002U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("6") PORT_CODE(KEYCODE_6) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x47)
 PORT_BIT(0x00000004U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("7") PORT_CODE(KEYCODE_7) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x40)
 PORT_BIT(0x00000008U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("8") PORT_CODE(KEYCODE_8) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x10)
 PORT_BIT(0x00000010U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("9") PORT_CODE(KEYCODE_9) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x17)
 PORT_BIT(0x00000020U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Minus") PORT_CODE(KEYCODE_MINUS) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x15)
 PORT_BIT(0x00000040U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Equals") PORT_CODE(KEYCODE_EQUALS) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x14)
 PORT_BIT(0x00000080U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Open Brace") PORT_CODE(KEYCODE_OPENBRACE) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x1d)
 PORT_BIT(0x00000100U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Close Brace") PORT_CODE(KEYCODE_CLOSEBRACE) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x1c)
 PORT_BIT(0x00000200U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Backslash") PORT_CODE(KEYCODE_BACKSLASH) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x1b)
 PORT_BIT(0x00000400U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Semicolon") PORT_CODE(KEYCODE_COLON) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x25)
 PORT_BIT(0x00000800U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Quote") PORT_CODE(KEYCODE_QUOTE) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x24)
 PORT_BIT(0x00001000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Tilde") PORT_CODE(KEYCODE_TILDE) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x3c)
 PORT_BIT(0x00002000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Comma") PORT_CODE(KEYCODE_COMMA) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x2f)
 PORT_BIT(0x00004000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("Slash") PORT_CODE(KEYCODE_SLASH) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x2d)
 PORT_BIT(0x00008000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("KP 0") PORT_CODE(KEYCODE_0_PAD) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x6e)
 PORT_BIT(0x00010000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("KP 1") PORT_CODE(KEYCODE_1_PAD) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x66)
 PORT_BIT(0x00020000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("KP 2") PORT_CODE(KEYCODE_2_PAD) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x64)
 PORT_BIT(0x00040000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("KP 3") PORT_CODE(KEYCODE_3_PAD) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x62)
 PORT_BIT(0x00080000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("KP 4") PORT_CODE(KEYCODE_4_PAD) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x5e)
 PORT_BIT(0x00100000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("KP 5") PORT_CODE(KEYCODE_5_PAD) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x5c)
 PORT_BIT(0x00200000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("KP 6") PORT_CODE(KEYCODE_6_PAD) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x5a)
 PORT_BIT(0x00400000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("KP 7") PORT_CODE(KEYCODE_7_PAD) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x5f)
 PORT_BIT(0x00800000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("KP 8") PORT_CODE(KEYCODE_8_PAD) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x5d)
 PORT_BIT(0x01000000U,IP_ACTIVE_HIGH,IPT_KEYBOARD) PORT_NAME("KP 9") PORT_CODE(KEYCODE_9_PAD) PORT_CHANGED_MEMBER(DEVICE_SELF,FUNC(hp150_state::key_changed),0x5b)
INPUT_PORTS_END
ROM_START(hp150)
 ROM_REGION(0x100000,"maincpu",ROMREGION_ERASEFF)
 ROM_LOAD("1818-3325_2343_u65_cn82262n.bin",0xb0000,0x8000,CRC(ea4eb924) SHA1(961203d8cad20abf451dc98f439162b430ff249f))
 ROM_LOAD("1818-3324_2343_u64_cn82263n.bin",0xe0000,0x8000,CRC(500347b6) SHA1(b956abc45b9aa82486fe0128dec7d29b8de81e47))
 ROM_LOAD("1818-3437_2419_u63_cn82280n.bin",0xe8000,0x8000,CRC(a8064faa) SHA1(aebab0fa62b1c5179c43f1260e720a43fe5b3f3e))
 ROM_LOAD("1818-3436_2419_u62_cn82279n.bin",0xf0000,0x8000,CRC(48d2107e) SHA1(57ad5c2f27541d35c1843eca0fd6ef01f26debd9))
 ROM_LOAD("1818-3435_2419_u61_cn82278n.bin",0xf8000,0x8000,CRC(12bd88a9) SHA1(32e7c5aa3819fe95502fd9015a9e38f747a95f57))
 ROM_REGION(0x4000,"chargen",0)
 ROM_LOAD("1818-3328_u513_cn62544n_char.bin",0,0x4000,CRC(7f1c1d3e) SHA1(75d0f282d5776486d9e33af9485611f76aab9f62))
ROM_END
} // anonymous namespace
COMP(1983,hp150,0,0,hp150,hp150,hp150_state,empty_init,"Hewlett-Packard","HP-150 (release D, diagnostic prototype)",MACHINE_NOT_WORKING|MACHINE_IMPERFECT_SOUND|MACHINE_IMPERFECT_GRAPHICS)
