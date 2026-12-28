#include "desktop/desktop.h"
#include <ApplicationServices/ApplicationServices.h>
#include <Carbon/Carbon.h>
#include <memory>

namespace {
class MacShortcuts final : public Shortcuts
{
public:
    explicit MacShortcuts(QObject *parent) : Shortcuts(parent) {}
    ~MacShortcuts() override
    {
        if (text) UnregisterEventHotKey(text);
        if (ocr) UnregisterEventHotKey(ocr);
        if (handler) RemoveEventHandler(handler);
    }
    void bind() override
    {
        const EventTypeSpec spec{kEventClassKeyboard, kEventHotKeyPressed};
        const auto target = GetApplicationEventTarget();
        if (InstallEventHandler(target, pressed, 1, &spec, this, &handler) == noErr) {
            const UInt32 mods = controlKey | optionKey;
            RegisterEventHotKey(kVK_ANSI_Z, mods, {signature, 1}, target, 0, &text);
            RegisterEventHotKey(kVK_ANSI_X, mods, {signature, 2}, target, 0, &ocr);
        }
        emit bindings(text ? "⌃ ⌥ Z" : "", ocr ? "⌃ ⌥ X" : "",
                      text && ocr ? "shortcuts.enabled" : "shortcuts.failed");
    }
private:
    static constexpr OSType signature = 0x554e444c;
    static OSStatus pressed(EventHandlerCallRef, EventRef event, void *user)
    {
        EventHotKeyID id{};
        GetEventParameter(event, kEventParamDirectObject, typeEventHotKeyID, nullptr, sizeof(id), nullptr, &id);
        if (id.signature != signature)
            return eventNotHandledErr;
        emit static_cast<MacShortcuts *>(user)->activated(id.id == 1 ? CaptureMode::Text : CaptureMode::Ocr);
        return noErr;
    }
    EventHotKeyRef text = nullptr, ocr = nullptr;
    EventHandlerRef handler = nullptr;
};

template<class T>
auto owned(T value)
{
    return std::unique_ptr<std::remove_pointer_t<T>, decltype(&CFRelease)>(value, CFRelease);
}

}

Shortcuts *Shortcuts::create(QObject *parent) { return new MacShortcuts(parent); }

Qt::MouseButtons Desktop::pointerButtons()
{
    if (CGEventSourceButtonState(kCGEventSourceStateCombinedSessionState, kCGMouseButtonRight))
        return Qt::RightButton;
    return CGEventSourceButtonState(kCGEventSourceStateCombinedSessionState, kCGMouseButtonLeft)
        ? Qt::LeftButton : Qt::NoButton;
}

QString Desktop::textBetween(QPoint start, QPoint)
{
    if (!AXIsProcessTrusted())
        return {};
    auto system = owned(AXUIElementCreateSystemWide());
    AXUIElementRef hit = nullptr;
    if (AXUIElementCopyElementAtPosition(system.get(), start.x(), start.y(), &hit) != kAXErrorSuccess)
        return {};
    auto element = owned(hit);
    for (int depth = 0; element && depth < 12; ++depth) {
        CFTypeRef value = nullptr;
        if (AXUIElementCopyAttributeValue(element.get(), kAXSubroleAttribute, &value) == kAXErrorSuccess) {
            auto role = owned(value);
            if (CFEqual(role.get(), kAXSecureTextFieldSubrole))
                return {};
        }
        if (AXUIElementCopyAttributeValue(element.get(), kAXSelectedTextAttribute, &value) == kAXErrorSuccess) {
            auto text = owned(value);
            if (CFGetTypeID(value) == CFStringGetTypeID())
                return QString::fromCFString(static_cast<CFStringRef>(value));
        }
        if (AXUIElementCopyAttributeValue(element.get(), kAXParentAttribute, &value) != kAXErrorSuccess)
            return {};
        element.reset(static_cast<AXUIElementRef>(const_cast<void *>(value)));
    }
    return {};
}
