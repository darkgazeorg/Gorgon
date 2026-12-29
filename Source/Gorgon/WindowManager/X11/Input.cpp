#include "X11.h"
#include "X11Keysym.h"
#include <X11/XKBlib.h>
#include <vector>


long keysym2ucs(KeySym keysym)
{
    int min = 0;
    int max = sizeof(keysymtab) / sizeof(struct codepair) - 1;
    int mid;
    
    if(keysym == 13 || keysym == 10) {
        return keysym;
    }

    /* first check for Latin-1 characters (1:1 mapping) */
    if ((keysym >= 0x0020 && keysym <= 0x007e) ||
        (keysym >= 0x00a0 && keysym <= 0x00ff))
        return keysym;

    /* also check for directly encoded 24-bit UCS characters */
    if ((keysym & 0xff000000) == 0x01000000)
        return keysym & 0x00ffffff;
    
    /* checkfor numpad */
    if (keysym > 0xff80 && keysym <= 0xffb9)
        return keysym - 0xff80;

    /* binary search in table */
    while (max >= min) {
        mid = (min + max) / 2;
        if (keysymtab[mid].keysym < keysym)
            min = mid + 1;
        else if (keysymtab[mid].keysym > keysym)
            max = mid - 1;
        else {
            /* found it */
            return keysymtab[mid].ucs;
        }
    }

    /* no matching Unicode value found */
    return 0xfffd;
}

namespace Gorgon :: WindowManager {

    namespace {
        int currentxkbgroup() {
            if(WindowManager::display && WindowManager::xkb) {
                XkbStateRec state{};
                if(XkbGetState(WindowManager::display, XkbUseCoreKbd, &state) == Success)
                    return state.group;
                return WindowManager::xkb_group;
            }
            return 0;
        }

        KeySym lookupkeysym(KeyCode kc, int group, bool shifted = false) {
            if(!WindowManager::display || kc == 0)
                return NoSymbol;

            if(WindowManager::xkb) {
                unsigned int mods_rtrn = 0;
                KeySym sym = NoSymbol;
                if(XkbLookupKeySym(WindowManager::display, kc, XkbBuildCoreState(shifted ? ShiftMask : 0, group & 0x3), &mods_rtrn, &sym))
                    return sym;
                return NoSymbol;
            }

            int keycount = 0;
            KeySym *keys = XGetKeyboardMapping(WindowManager::display, kc, 1, &keycount);
            if(!keys)
                return NoSymbol;

            KeySym sym = NoSymbol;
            int idx = shifted ? 1 : 0;
            if(keycount > idx)
                sym = keys[idx];
            XFree(keys);
            return sym;
        }
    }

    std::string osgetkeyname(Input::Keyboard::Key key) {
        int group = currentxkbgroup();
        KeySym keysym = lookupkeysym((KeyCode)key, group, false);
        if(keysym == NoSymbol)
            return "";

        // Use the shifted (capital) keysym only when the unshifted keysym is a letter
        // (e.g. 'ı' -> 'I', 'i' -> 'İ', 'ğ' -> 'Ğ', 'ü' -> 'Ü', 'ş' -> 'Ş', 'ö' -> 'Ö', 'ç' -> 'Ç'),
        // while keeping the primary unshifted symbol for punctuation keys (',', '.', '*', '-', '"', '<').
        KeySym shifted = lookupkeysym((KeyCode)key, group, true);
        if(shifted != NoSymbol && shifted != keysym) {
            Char u0 = keysym2ucs(keysym);
            if((u0 >= 'a' && u0 <= 'z') || u0 > 0x7f) {
                Char u1 = keysym2ucs(shifted);
                if(u1 != 0xfffd && u1 > 0x20)
                    keysym = shifted;
            }
        }
        
        std::string ret;
        Char c = keysym2ucs(keysym);
        if(c == 0xfffd)
            return "";
        String::AppendUnicode(ret, c);
        
        return ret;
    }
    
    Input::Mouse::Button buttonfromx11(unsigned btn) {
        using Input::Mouse::Button;
        switch(btn) {
        case 1:
            return Button::Left;
        case 2:
            return Button::Middle;
        case 3:
            return Button::Right;
        case 8:
            return Button::X1;
        case 9:
            return Button::X2;
        case 10:
            return Button::X3;
        case 11:
            return Button::X4;
        case 12:
            return Button::X5;
        case 13:
            return Button::X6;
        default:
            return Button::None;
        }
    }
    
    Input::Keyboard::Key mapx11key(KeySym key, unsigned int keycode, int group) {
        if(key == 'i') {
            int g = (group >= 0) ? group : currentxkbgroup();
            KeySym keysym = lookupkeysym((KeyCode)keycode, g, true);
            if(keysym != NoSymbol && keysym != 'I')
                return keycode + Input::Keyboard::Keycodes::OSTransport;
        }
        
        if(key >= 'a' && key <='z')
            return key + ('A' - 'a');
        
        if(key >= '0' && key <='9')
            return key;
        
        if(key >= 'A' && key <='Z')
            return key;
        
        switch(key) {
            case XK_Shift_L:
            case XK_Shift_R:
                return (keycode == 62 || key == XK_Shift_R) ? Input::Keyboard::Keycodes::RShift : Input::Keyboard::Keycodes::Shift;
            case XK_Control_L:
            case XK_Control_R:
                return (keycode == 105 || key == XK_Control_R) ? Input::Keyboard::Keycodes::RControl : Input::Keyboard::Keycodes::Control;
            case XK_Alt_L:
            case XK_Alt_R:
            case XK_ISO_Level3_Shift:
            case XK_Mode_switch:
                return (keycode == 108 || key != XK_Alt_L) ? Input::Keyboard::Keycodes::RAlt : Input::Keyboard::Keycodes::Alt;
            case XK_Super_L:
            case XK_Super_R:
                return (keycode == 134 || key == XK_Super_R) ? Input::Keyboard::Keycodes::RMeta : Input::Keyboard::Keycodes::Meta;
                
            case XK_Home:
                return Input::Keyboard::Keycodes::Home;
            case XK_End:
                return Input::Keyboard::Keycodes::End;
            case XK_Insert:
                return Input::Keyboard::Keycodes::Insert;
            case XK_Delete:
                return Input::Keyboard::Keycodes::Delete;
            case XK_Prior:
                return Input::Keyboard::Keycodes::PageUp;
            case XK_Next:
                return Input::Keyboard::Keycodes::PageDown;

            case XK_Print:
                return Input::Keyboard::Keycodes::PrintScreen;
            case XK_Pause:
                return Input::Keyboard::Keycodes::Pause;

            case XK_Menu:
                return Input::Keyboard::Keycodes::Menu;

            case XK_Caps_Lock:
                return Input::Keyboard::Keycodes::CapsLock;
            case XK_Num_Lock:
                return Input::Keyboard::Keycodes::Numlock;
            case XK_Scroll_Lock:
                return Input::Keyboard::Keycodes::ScrollLock;

            case XK_Return:
                return Input::Keyboard::Keycodes::Enter;
            case XK_Tab:
                return Input::Keyboard::Keycodes::Tab;
            case XK_BackSpace:
                return Input::Keyboard::Keycodes::Backspace;
            case XK_space:
                return Input::Keyboard::Keycodes::Space;
            case XK_Escape:
                return Input::Keyboard::Keycodes::Escape;

            case XK_Left:
                return Input::Keyboard::Keycodes::Left;
            case XK_Up:
                return Input::Keyboard::Keycodes::Up;
            case XK_Right:
                return Input::Keyboard::Keycodes::Right;
            case XK_Down:
                return Input::Keyboard::Keycodes::Down;

            case XK_F1:
                return Input::Keyboard::Keycodes::F1;
            case XK_F2:
                return Input::Keyboard::Keycodes::F2;
            case XK_F3:
                return Input::Keyboard::Keycodes::F3;
            case XK_F4:
                return Input::Keyboard::Keycodes::F4;
            case XK_F5:
                return Input::Keyboard::Keycodes::F5;
            case XK_F6:
                return Input::Keyboard::Keycodes::F6;
            case XK_F7:
                return Input::Keyboard::Keycodes::F7;
            case XK_F8:
                return Input::Keyboard::Keycodes::F8;
            case XK_F9:
                return Input::Keyboard::Keycodes::F9;
            case XK_F10:
                return Input::Keyboard::Keycodes::F10;
            case XK_F11:
                return Input::Keyboard::Keycodes::F11;
            case XK_F12:
                return Input::Keyboard::Keycodes::F12;


            case XK_KP_0:
            case XK_KP_Insert:
                return Input::Keyboard::Keycodes::Numpad_0;
            case XK_KP_1:
            case XK_KP_End:
                return Input::Keyboard::Keycodes::Numpad_1;
            case XK_KP_2:
            case XK_KP_Down:
                return Input::Keyboard::Keycodes::Numpad_2;
            case XK_KP_3:
            case XK_KP_Next:
                return Input::Keyboard::Keycodes::Numpad_3;
            case XK_KP_4:
            case XK_KP_Left:
                return Input::Keyboard::Keycodes::Numpad_4;
            case XK_KP_5:
            case XK_KP_Begin:
                return Input::Keyboard::Keycodes::Numpad_5;
            case XK_KP_6:
            case XK_KP_Right:
                return Input::Keyboard::Keycodes::Numpad_6;
            case XK_KP_7:
            case XK_KP_Home:
                return Input::Keyboard::Keycodes::Numpad_7;
            case XK_KP_8:
            case XK_KP_Up:
                return Input::Keyboard::Keycodes::Numpad_8;
            case XK_KP_9:
            case XK_KP_Prior:
                return Input::Keyboard::Keycodes::Numpad_9;
            case XK_KP_Decimal:
                return Input::Keyboard::Keycodes::Numpad_Decimal;
            case XK_KP_Divide:
                return Input::Keyboard::Keycodes::Numpad_Div;
            case XK_KP_Multiply:
                return Input::Keyboard::Keycodes::Numpad_Mult;
            case XK_KP_Enter:
                return Input::Keyboard::Keycodes::Numpad_Enter;
            case XK_KP_Add:
                return Input::Keyboard::Keycodes::Numpad_Plus;
            case XK_KP_Subtract:
                return Input::Keyboard::Keycodes::Numpad_Minus;
        }
        return keycode + Input::Keyboard::Keycodes::OSTransport;
    }

    namespace {
        bool isaltgrheld(const Gorgon::internal::windowdata *data) {
            if(!data) return false;
            for(const auto &kv : data->pressed) {
                if(kv.second.altgr)
                    return true;
            }
            return false;
        }

        bool canproducechar(const Gorgon::internal::windowdata *data) {
            if(!Input::Keyboard::CurrentModifier.IsModified())
                return true;
            // Allow AltGr (ISO_Level3_Shift / Mode_switch) combinations (such as {[]}\| on Turkish layouts)
            // to emit character events as long as Ctrl and Meta are not pressed.
            auto mod = Input::Keyboard::CurrentModifier;
            if(((mod & Input::Keyboard::Modifier::Ctrl) || (mod & Input::Keyboard::Modifier::Meta)) == 0 && isaltgrheld(data))
                return true;
            return false;
        }

        bool isprintablechar(Input::Keyboard::Char c) {
            return c != 0xfffd && (c >= 0x20 || c == '\t' || c == 13) && (c < 0x7f || c > 0x9f);
        }

        void emit_utf8_chars(const char *buf, int len, Window &wind) {
            int i = 0;
            while(i < len) {
                unsigned char b0 = static_cast<unsigned char>(buf[i]);
                Input::Keyboard::Char cp = 0xfffd;
                int bytes = 1;

                if(b0 < 0x80) {
                    cp = b0;
                }
                else if((b0 & 0xE0) == 0xC0 && i + 1 < len) {
                    unsigned char b1 = static_cast<unsigned char>(buf[i + 1]);
                    if((b1 & 0xC0) == 0x80) {
                        Input::Keyboard::Char v = ((b0 & 0x1F) << 6) | (b1 & 0x3F);
                        if(v >= 0x80) {
                            cp = v;
                            bytes = 2;
                        }
                    }
                }
                else if((b0 & 0xF0) == 0xE0 && i + 2 < len) {
                    unsigned char b1 = static_cast<unsigned char>(buf[i + 1]);
                    unsigned char b2 = static_cast<unsigned char>(buf[i + 2]);
                    if((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80) {
                        Input::Keyboard::Char v = ((b0 & 0x0F) << 12) | ((b1 & 0x3F) << 6) | (b2 & 0x3F);
                        if(v >= 0x800 && (v < 0xD800 || v > 0xDFFF)) {
                            cp = v;
                            bytes = 3;
                        }
                    }
                }
                else if((b0 & 0xF8) == 0xF0 && i + 3 < len) {
                    unsigned char b1 = static_cast<unsigned char>(buf[i + 1]);
                    unsigned char b2 = static_cast<unsigned char>(buf[i + 2]);
                    unsigned char b3 = static_cast<unsigned char>(buf[i + 3]);
                    if((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80 && (b3 & 0xC0) == 0x80) {
                        Input::Keyboard::Char v = ((b0 & 0x07) << 18) | ((b1 & 0x3F) << 12) | ((b2 & 0x3F) << 6) | (b3 & 0x3F);
                        if(v >= 0x10000 && v <= 0x10FFFF) {
                            cp = v;
                            bytes = 4;
                        }
                    }
                }

                i += bytes;
                if(isprintablechar(cp))
                    wind.CharacterEvent(cp);
            }
        }

        void emit_keypress_chars(XEvent &event, Gorgon::internal::windowdata *data, Window &wind) {
            if(data && data->xic) {
                char stack_buf[64];
                std::vector<char> dyn_buf;
                char *buf = stack_buf;
                int cap = static_cast<int>(sizeof(stack_buf));
                KeySym ks = NoSymbol;
                Status status = 0;

                int len = Xutf8LookupString(data->xic, &event.xkey, buf, cap, &ks, &status);
                if(status == XBufferOverflow && len > 0) {
                    dyn_buf.resize(len + 1);
                    buf = dyn_buf.data();
                    cap = static_cast<int>(dyn_buf.size());
                    len = Xutf8LookupString(data->xic, &event.xkey, buf, cap, &ks, &status);
                }

                if((status == XLookupChars || status == XLookupBoth) && len > 0) {
                    emit_utf8_chars(buf, len, wind);
                }
                else if(status == XLookupKeySym) {
                    Input::Keyboard::Char c = keysym2ucs(ks);
                    if(isprintablechar(c))
                        wind.CharacterEvent(c);
                }
                return;
            }

            KeySym ks = NoSymbol;
            XLookupString(&event.xkey, nullptr, 0, &ks, nullptr);
            Input::Keyboard::Char c = keysym2ucs(ks);
            if(isprintablechar(c))
                wind.CharacterEvent(c);
        }

        void syncaltmodifier(const Gorgon::internal::windowdata *data) {
            if(!data) return;
            for(const auto &kv : data->pressed) {
                auto k = kv.second.key;
                if(k == Input::Keyboard::Keycodes::Alt || k == Input::Keyboard::Keycodes::RAlt) {
                    Input::Keyboard::CurrentModifier.Add(Input::Keyboard::Modifier::Alt);
                    return;
                }
            }
        }

        void dispatch_keyrelease(Window &wind, Gorgon::internal::windowdata *data, Input::Keyboard::Key ggekey) {
            Input::Keyboard::CurrentModifier.Remove(ggekey);
            if(ggekey == Input::Keyboard::Keycodes::Alt || ggekey == Input::Keyboard::Keycodes::RAlt)
                syncaltmodifier(data);

            // Preview event is broadcast to all preview listeners on release
            wind.KeyPreviewEvent(ggekey, 0.0f);

            if(data->handlers.count(ggekey) > 0 && data->handlers[ggekey] != wind.KeyEvent.EmptyToken) {
                wind.KeyEvent.FireFor(data->handlers[ggekey], ggekey, 0.f);
                data->handlers[ggekey] = wind.KeyEvent.EmptyToken;
            }
            else {
                wind.KeyEvent(ggekey, 0.f);
            }
        }
    }
    
    void assertkeys(Window &wind, Gorgon::internal::windowdata *data) {
        char keys[32];
        XQueryKeymap(WindowManager::display, keys);

        for(auto it = data->filtered_pressed.begin(); it != data->filtered_pressed.end();) {
            KeyCode kc = *it;
            if(kc == 0 || (keys[kc >> 3] & (1 << (kc & 7))) == 0)
                it = data->filtered_pressed.erase(it);
            else
                ++it;
        }

        for(auto it = data->pressed.begin(); it != data->pressed.end();) {
            KeyCode kc = it->first;
            if(kc == 0 || (keys[kc >> 3] & (1 << (kc & 7))) == 0) {
                auto ggekey = it->second.key;
                it = data->pressed.erase(it);
                dispatch_keyrelease(wind, data, ggekey);
            }
            else {
                ++it;
            }
        }
    }
        
    void handlekeypressevent(XEvent event, Window &wind) { 
        auto data = WindowManager::internal::getdata(wind);
        KeyCode orig_kc = static_cast<KeyCode>(event.xkey.keycode);

        if(data && data->xic && XFilterEvent(&event, data->handle)) {
            if(orig_kc != 0)
                data->filtered_pressed.insert(orig_kc);
            return;
        }

        // Synthetic or XIM-rewritten composed KeyPress (keycode == 0) carries only characters.
        if(event.xkey.keycode == 0) {
            if(orig_kc != 0)
                data->filtered_pressed.insert(orig_kc);
            if(canproducechar(data))
                emit_keypress_chars(event, data, wind);
            return;
        }

        KeyCode kc = orig_kc;
        data->filtered_pressed.erase(kc);

        int group = WindowManager::xkb ? XkbGroupForCoreState(event.xkey.state) : 0;
        auto key = lookupkeysym(kc, group, false);
        auto ggekey = WindowManager::mapx11key(key, kc, group);
        bool is_altgr = (key == XK_ISO_Level3_Shift || key == XK_Mode_switch);
        data->pressed[kc] = {ggekey, is_altgr};

        Input::Keyboard::CurrentModifier.Add(ggekey);

        // Preview event is broadcast to all preview listeners on press
        wind.KeyPreviewEvent(ggekey, 1.0f);

        Input::AllowCharEvent = false;
        auto token = wind.KeyEvent(ggekey, true);
        if(token != wind.KeyEvent.EmptyToken && !Input::AllowCharEvent) {
            data->handlers[ggekey]=token;
            if(data->xic && !Input::Keyboard::Keycodes::IsModifier(ggekey)) {
                if(char *r = Xutf8ResetIC(data->xic))
                    XFree(r);
            }
            return;
        }
        
        if(canproducechar(data)) {
            emit_keypress_chars(event, data, wind);
        }
        else if(data->xic && !Input::Keyboard::Keycodes::IsModifier(ggekey)) {
            if(char *r = Xutf8ResetIC(data->xic))
                XFree(r);
        }
    }
    
    void handlekeyreleaseevent(XEvent event, Window &wind) {
        if(event.xkey.keycode == 0)
            return;

        KeyCode kc = static_cast<KeyCode>(event.xkey.keycode);
        auto data = WindowManager::internal::getdata(wind);

        if(XEventsQueued(WindowManager::display, QueuedAfterReading)) {
            XEvent nextevent;
            XPeekEvent(WindowManager::display, &nextevent);
            
            if(nextevent.type == KeyPress && nextevent.xkey.time == event.xkey.time && 
                nextevent.xkey.keycode == event.xkey.keycode
            ) {
                XNextEvent(WindowManager::display, &nextevent);

                if(data && data->xic && XFilterEvent(&nextevent, data->handle))
                    return;

                if(nextevent.xkey.keycode == 0) {
                    if(canproducechar(data))
                        emit_keypress_chars(nextevent, data, wind);
                    return;
                }

                auto pit = data->pressed.find(kc);
                if(pit == data->pressed.end() && data->filtered_pressed.count(kc) > 0)
                    return;

                Input::Keyboard::Key ggekey = 0;
                if(pit != data->pressed.end()) {
                    ggekey = pit->second.key;
                }
                else {
                    int group = WindowManager::xkb ? XkbGroupForCoreState(event.xkey.state) : 0;
                    auto key = lookupkeysym(kc, group, false);
                    ggekey = WindowManager::mapx11key(key, kc, group);
                }

                if(data->handlers.count(ggekey)>0 && data->handlers[ggekey] != wind.KeyEvent.EmptyToken) {
                    //if keypress handled, key will not be repeated.
                    //what about backspace, arrow keys and delete?
                }
                else if(canproducechar(data)) {
                    emit_keypress_chars(nextevent, data, wind);
                }
        
                return;
            }
        }

        bool filtered = false;
        if(data && data->xic)
            filtered = (XFilterEvent(&event, data->handle) != False);

        auto pit = data->pressed.find(kc);
        if(pit != data->pressed.end()) {
            auto ggekey = pit->second.key;
            data->pressed.erase(pit);
            dispatch_keyrelease(wind, data, ggekey);
            return;
        }

        if(data->filtered_pressed.erase(kc) > 0 || filtered)
            return;

        int group = WindowManager::xkb ? XkbGroupForCoreState(event.xkey.state) : 0;
        auto key = lookupkeysym(kc, group, false);
        auto ggekey = WindowManager::mapx11key(key, kc, group);
        dispatch_keyrelease(wind, data, ggekey);
    }
    
    void handlebuttonpressevent(XEvent event, Window &wind) {
        if(event.xbutton.button==4) {
            wind.mouse_event(Input::Mouse::EventType::Scroll_Vert, {event.xbutton.x, event.xbutton.y}, WindowManager::buttonfromx11(event.xbutton.button), 1);
        }
        else if(event.xbutton.button==5) {
            wind.mouse_event(Input::Mouse::EventType::Scroll_Vert, {event.xbutton.x, event.xbutton.y}, WindowManager::buttonfromx11(event.xbutton.button), -1);
        }
        else {
            wind.mouse_down({event.xbutton.x, event.xbutton.y}, WindowManager::buttonfromx11(event.xbutton.button));
        }
    }
    
    void handlebuttonreleaseevent(XEvent event, Window &wind) {
        if(event.xbutton.button < 4 || event.xbutton.button > 7) {
            wind.mouse_up({event.xbutton.x, event.xbutton.y}, WindowManager::buttonfromx11(event.xbutton.button));
        }
    }
    
    void handleinputevent(XEvent event, Window &wind) {
        switch(event.type) {
        case KeyPress:
            handlekeypressevent(event, wind);
            break;
        
        case KeyRelease:
            handlekeyreleaseevent(event, wind);
            break;
            
        case ButtonPress:
            handlebuttonpressevent(event, wind);
            break;
            
        case ButtonRelease:
            handlebuttonreleaseevent(event, wind);
            break;
        }
    }
}
