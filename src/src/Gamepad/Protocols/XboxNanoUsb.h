#ifndef DC_OGX_XBOX_NANO_USB_H
#define DC_OGX_XBOX_NANO_USB_H
#include "Gamepad/Protocols/XboxNanoReport.h"
#include <stdint.h>
#include <stddef.h>

// Bounded, Nano-only HID descriptor decoder. No allocations and no per-report
// descriptor parsing. Standard HID items, independent offsets per report ID.
// Layout conventions: SDL Xbox descriptor path (12/15-button sets).
class XboxNanoUsbLayout {
    struct Field { uint16_t offset=0; uint8_t bits=0; int32_t min=0,max=0; };
    struct Layout { uint8_t id=0; uint16_t bits=0; Field axes[6]{}, hat{}, z16{}, buttons[16]{}; bool game=false; bool invalid=false; };
    struct Global { uint32_t page=0, size=0,count=0; int32_t min=0,max=0; uint8_t id=0; };
    Layout layouts_[8]{};
    uint8_t count_=0;
    bool numbered_=false, gamepad_=false, complete_=false, compatibility_=false;
    static int32_t signed_value(uint32_t v,unsigned bits) {
        if(bits==32) return static_cast<int32_t>(v);
        return (v & (uint32_t(1)<<(bits-1))) ? static_cast<int32_t>(int64_t(v)-(int64_t(1)<<bits)) : static_cast<int32_t>(v);
    }
    Layout* layout(uint8_t id) {
        for(unsigned i=0;i<count_;++i) if(layouts_[i].id==id) return &layouts_[i];
        if(count_==8) return nullptr;
        auto& l=layouts_[count_++]; l.id=id; return &l;
    }
    static void field(Field& f,const Global& g,uint16_t off,Layout& l) {
        if(f.bits || !g.size || g.size>16) {l.invalid=true;return;}
        f={off,static_cast<uint8_t>(g.size),g.min,g.max};
    }
    static int axis_index(uint32_t usage,const Global& g) {
        if(usage==0x10030) return 0;
        if(usage==0x10031) return 1;
        if(usage==0x10033) return 2;
        if(usage==0x10034) return 3;
        if(usage==0x10032) return g.size==16 && g.max!=1023 ? 2 : 4;
        if(usage==0x10035) return g.size==16 && g.max!=1023 ? 3 : 5;
        if(usage==0x200c5) return 4; // brake
        if(usage==0x200c4) return 5; // accelerator
        return -1;
    }
    // Native Nano uses sparse HID button usages 1,2,4,5,7,8,11..15.
    // Older dense Xbox HID descriptors use usages 1..11 (12 may be reserved).
    // Distinguish by actual declared usages, not the number of active bits.
    static unsigned button_scheme(const Layout& l) {
        constexpr unsigned sparse[] = {0,1,3,4,6,7,10,11,12,13,14};
        bool sparse_ok=true;
        for(unsigned i:sparse) if(l.buttons[i].bits!=1) sparse_ok=false;
        if(sparse_ok && !l.buttons[15].bits) return 15;
        for(unsigned i=0;i<11;++i) if(l.buttons[i].bits!=1) return 0;
        for(unsigned i=12;i<16;++i) if(l.buttons[i].bits) return 0;
        return 12;
    }
    static bool usable(const Layout& l) {
        if(!l.game||l.invalid||!l.hat.bits) return false;
        if(!((l.hat.min==0&&l.hat.max==7)||(l.hat.min==1&&l.hat.max==8))) return false;
        for(unsigned i=0;i<6;++i) if(!l.axes[i].bits||l.axes[i].max<=l.axes[i].min) return false;
        return button_scheme(l)!=0;
    }
    // The captured unnumbered report is identified by descriptor fields,
    // not by byte-for-byte identity of a Windows-reconstructed descriptor.
    static bool captured_layout(const Layout& l) {
        if(!l.game||l.invalid||l.id||l.bits!=120||l.hat.offset!=96||l.hat.bits!=4||
           l.hat.min!=1||l.hat.max!=8||l.z16.offset!=64||l.z16.bits!=16||l.z16.min!=0)
            return false;
        for(unsigned i=0;i<4;++i) if(l.axes[i].offset!=i*16||l.axes[i].bits!=16||l.axes[i].min!=0) return false;
        if(l.axes[4].bits||l.axes[5].bits) return false;
        for(unsigned i=0;i<16;++i) if(l.buttons[i].bits!=1||l.buttons[i].offset!=80+i) return false;
        return true;
    }
    static uint32_t get(const uint8_t* p,const Field& f) {
        uint32_t v=0;for(unsigned i=0;i<f.bits;++i) v|=uint32_t((p[(f.offset+i)/8]>>((f.offset+i)%8))&1u)<<i;return v;
    }
    static int16_t stick(const uint8_t* p,const Field& f) {
        // SDL's Xbox descriptor path uses the whole 16-bit stick value.
        // Do not scale an unsigned 16-bit stick by an erroneously narrow
        // descriptor logical range (e.g. the Windows-reconstructed 0..255).
        if(f.bits==16) {
            const uint16_t raw=static_cast<uint16_t>(get(p,f));
            return f.min<0?static_cast<int16_t>(signed_value(raw,16)):xbox_nano_axis(raw);
        }
        return static_cast<int16_t>(scaled(p,f,65535)-32768);
    }
    static int32_t scaled(const uint8_t* p,const Field& f,int32_t span) {
        const uint32_t raw=get(p,f);
        if(f.min==0 && f.max==span) return raw>static_cast<uint32_t>(span)?span:static_cast<int32_t>(raw);
        int32_t v=f.min<0?signed_value(raw,f.bits):static_cast<int32_t>(raw);
        if(v<f.min) v=f.min;
        if(v>f.max) v=f.max;
        return static_cast<int32_t>(((int64_t(v)-f.min)*span+(int64_t(f.max)-f.min)/2)/(int64_t(f.max)-f.min));
    }
public:
    bool parse(const uint8_t* d,size_t n) {
        for(auto& l:layouts_) l=Layout{};
        count_=0; numbered_=gamepad_=complete_=compatibility_=false;
        if(!d||!n||n>4096)return false;
        Global g{},stack[4]{};unsigned sp=0,depth=0;bool inside=false;
        uint32_t uses[32]{},lo=0,hi=0;unsigned nu=0;bool range=false;
        for(size_t i=0;i<n;) {
            const uint8_t tag=d[i++];if(tag==0xfe){if(n-i<2)return false;unsigned s=d[i];i+=2;if(n-i<s)return false;i+=s;continue;}
            const unsigned sz=(tag&3)==3?4:tag&3; if(n-i<sz)return false;
            uint32_t v=0;for(unsigned j=0;j<sz;++j)v|=uint32_t(d[i++])<<(j*8);
            const unsigned type=tag&0xfc;
            switch(type) {
                case 0x04:g.page=v;break;
                case 0x14:g.min=sz?signed_value(v,sz*8):0;break;
                case 0x24:g.max=g.min<0&&sz?signed_value(v,sz*8):static_cast<int32_t>(v);break;
                case 0x74:g.size=v;break;
                case 0x94:g.count=v;break;
                case 0x84:if(!v||v>255)return false;g.id=static_cast<uint8_t>(v);numbered_=true;break;
                case 0xa4:if(sp==4)return false;stack[sp++]=g;break;
                case 0xb4:if(!sp)return false;g=stack[--sp];break;
                case 0x08:if(nu==32)return false;uses[nu++]=sz==4?v:(g.page<<16)|v;break;
                case 0x18:lo=sz==4?v:(g.page<<16)|v;range=true;break;
                case 0x28:hi=sz==4?v:(g.page<<16)|v;break;
                case 0xa0:
                    if(!depth){inside=v==1&&nu&& (uses[0]==0x10004||uses[0]==0x10005);gamepad_|=inside;}
                    ++depth;break;
                case 0xc0:if(!depth)return false;if(!--depth)inside=false;break;
                case 0x80: {
                    Layout* l=layout(g.id);if(!l||!g.size||g.size>512||g.count>512||g.size*g.count>512||l->bits+g.size*g.count>512)return false;
                    if(inside&&!(v&1)&&(v&2)) {
                        l->game=true;
                        for(unsigned j=0;j<g.count;++j){
                            const uint32_t u=j<nu?uses[j]:range&&lo+j-nu<=hi?lo+j-nu:0;
                            const auto off=static_cast<uint16_t>(l->bits+j*g.size);
                            const int a=axis_index(u,g);
                            if(u==0x10032 && g.size==16 && g.max!=1023)field(l->z16,g,off,*l);
                            else if(a>=0)field(l->axes[a],g,off,*l);
                            else if(u==0x10039)field(l->hat,g,off,*l);
                            else if(u>=0x90001&&u<=0x90010)field(l->buttons[u-0x90001],g,off,*l);
                        }
                    }
                    l->bits=static_cast<uint16_t>(l->bits+g.size*g.count);break;
                }
                default:break;
            }
            if((tag&0x0c)==0){nu=0;range=false;lo=hi=0;}
        }
        if(depth||sp||!gamepad_)return false;
        for(unsigned i=0;i<count_;++i) {
            auto& l=layouts_[i];
            if(!numbered_ && captured_layout(l)) { compatibility_=complete_=true; continue; }
            if(!l.axes[2].bits && l.z16.bits) l.axes[2]=l.z16;
            if(usable(l)) complete_=true;
        }
        return complete_;
    }
    static bool is_gamepad(const uint8_t* d,size_t n) {
        if(!d||!n||n>4096)return false;
        uint32_t page=0,usage=0, pages[4]{};unsigned depth=0,sp=0;
        for(size_t i=0;i<n;) {
            const uint8_t tag=d[i++];if(tag==0xfe){if(n-i<2)return false;unsigned len=d[i];i+=2;if(n-i<len)return false;i+=len;continue;}
            const unsigned sz=(tag&3)==3?4:tag&3;if(n-i<sz)return false;
            uint32_t v=0;for(unsigned j=0;j<sz;++j)v|=uint32_t(d[i++])<<(8*j);
            switch(tag&0xfc){
                case 0x04:page=v;break;
                case 0x08:usage=sz==4?v:(page<<16)|v;break;
                case 0xa4:if(sp==4)return false;pages[sp++]=page;break;
                case 0xb4:if(!sp)return false;page=pages[--sp];break;
                case 0xa0:if(!depth&&v==1&&(usage==0x10004||usage==0x10005))return true;++depth;break;
                case 0xc0:if(!depth)return false;--depth;break;
                default:break;
            }
            if((tag&0x0c)==0)usage=0;
        }
        return false;
    }
    bool complete()const{return complete_;}
    bool compatibility()const{return compatibility_;}
    // Decodes the 15-byte, report-ID-zero Windows HID report independently of
    // descriptor availability. Its structure comes from controller_analyzer.py
    // and the 045e:0b4e / 045e:0b4f captured reports.
    // This format combines LT and RT into one Z axis. It cannot retain both
    // triggers pressed simultaneously; native 0x01 reports do retain them.
    static bool decode_windows_compat(const uint8_t* p,size_t n,XboxNanoState* out) {
        if (!p||!out||n!=15||p[13]!=0||p[14]!=0||p[12]>8u)
            return false;
        XboxNanoState s{};
        s.lx=xbox_nano_axis(xbox_nano_le16(p+0));
        s.ly=xbox_nano_axis(xbox_nano_le16(p+2));
        s.rx=xbox_nano_axis(xbox_nano_le16(p+4));
        s.ry=xbox_nano_axis(xbox_nano_le16(p+6));
        const int32_t z=(int32_t)xbox_nano_le16(p+8)-32768;
        if(z>0) s.lt=(uint16_t)((z*1023+16383)/32767);
        if(z<0) s.rt=(uint16_t)((-z*1023+16384)/32768);
        static const uint16_t buttons[]={XN_A,XN_B,XN_X,XN_Y,XN_LB,XN_RB,XN_VIEW,XN_MENU,XN_L3,XN_R3,XN_GUIDE};
        const uint16_t bits=xbox_nano_le16(p+10);
        for(unsigned i=0;i<11;++i) if(bits&(1u<<i)) s.buttons|=buttons[i];
        static const uint8_t hats[]={0,XN_UP,XN_UP|XN_RIGHT,XN_RIGHT,XN_DOWN|XN_RIGHT,XN_DOWN,XN_DOWN|XN_LEFT,XN_LEFT,XN_UP|XN_LEFT};
        s.dpad=(p[12]<9)?hats[p[12]]:0;
        *out=s;
        return true;
    }
    bool decode(const uint8_t* p,size_t n,XboxNanoState* out)const {
        if(!p||!n||!out)return false;
        // Compatibility reports have one merged trigger axis; simultaneous values cannot be recovered.
        if(compatibility_) return decode_windows_compat(p,n,out);
        const uint8_t id=numbered_?p[0]:0;
        const size_t header=numbered_?1:0;
        for(unsigned i=0;i<count_;++i){const auto& l=layouts_[i];if(l.id!=id||!usable(l))continue;
            const size_t expected=header+(l.bits+7u)/8u;
            if(n<expected||n>64)return false;
            // Additional endpoint padding is accepted only if all zero.
            for(size_t j=expected;j<n;++j)if(p[j])return false;
            const auto* q=p+header;XboxNanoState s{};
            s.lx=stick(q,l.axes[0]);s.ly=stick(q,l.axes[1]);
            s.rx=stick(q,l.axes[2]);s.ry=stick(q,l.axes[3]);
            s.lt=static_cast<uint16_t>(scaled(q,l.axes[4],1023));s.rt=static_cast<uint16_t>(scaled(q,l.axes[5],1023));
            static const uint8_t hats[]={0,XN_UP,XN_UP|XN_RIGHT,XN_RIGHT,XN_DOWN|XN_RIGHT,XN_DOWN,XN_DOWN|XN_LEFT,XN_LEFT,XN_UP|XN_LEFT};
            unsigned h=get(q,l.hat);if(l.hat.min==0&&l.hat.max==7)h=h<8?h+1:9;s.dpad=h<9?hats[h]:0;
            static const uint16_t b12[]={XN_A,XN_B,XN_X,XN_Y,XN_LB,XN_RB,XN_VIEW,XN_MENU,XN_L3,XN_R3,XN_GUIDE,0};
            static const uint16_t b15[]={XN_A,XN_B,0,XN_X,XN_Y,0,XN_LB,XN_RB,0,0,XN_VIEW,XN_MENU,XN_GUIDE,XN_L3,XN_R3};
            const unsigned nb=button_scheme(l);const auto* map=nb==12?b12:b15;
            for(unsigned j=0;j<nb;++j)if(l.buttons[j].bits==1&&get(q,l.buttons[j]))s.buttons|=map[j];
            *out=s;return true;
        }
        return false;
    }
};
#endif
