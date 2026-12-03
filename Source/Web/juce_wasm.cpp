// ============================================================================
// Aquanode Modular (Web): the WebAssembly backend for JUCE 9.0.6.
// build.py copies this file into JUCE (modules/juce_core/native/) and includes it from four modules,
// each with its AQWEB_JUCE_PART:
//   1  juce_core        files, folders and the OS (no network)
//   2  juce_events      the message queue the host pumps
//   3  juce_graphics    typefaces: Roboto, built in
//   4  juce_gui_basics  windows, mouse, menus, file choosers, message boxes
// ============================================================================

#if AQWEB_JUCE_PART == 1   // ---------------------------------------- juce_core: files, folders and the OS (no network)
/*  Aquanode Web: the OS-level bits of juce_core for WebAssembly.
    - threads are cooperative (see juce_Thread.cpp): they take turns between audio blocks
    - files live in Emscripten's in-memory file system under /aquanode
    - no network from inside the engine (the page does any fetching) */
#include <dirent.h>
#include <sys/stat.h>

namespace juce
{

JUCE_API bool JUCE_CALLTYPE Process::isForegroundProcess() { return true; }

static File wasmFolder (const char* sub)
{
    File f (String ("/aquanode/") + sub);
    f.createDirectory();
    return f;
}

File File::getSpecialLocation (const SpecialLocationType type)
{
    switch (type)
    {
        case userHomeDirectory:               return wasmFolder ("home");
        case userDocumentsDirectory:          return wasmFolder ("home/Documents");
        case userMusicDirectory:              return wasmFolder ("home/Music");
        case userMoviesDirectory:             return wasmFolder ("home/Videos");
        case userPicturesDirectory:           return wasmFolder ("home/Pictures");
        case userDesktopDirectory:            return wasmFolder ("home/Desktop");
        case userApplicationDataDirectory:    return wasmFolder ("home/.config");
        case commonDocumentsDirectory:
        case commonApplicationDataDirectory:  return wasmFolder ("common");
        case globalApplicationsDirectory:     return wasmFolder ("apps");
        case tempDirectory:                   return wasmFolder ("tmp");
        case invokedExecutableFile:
        case currentExecutableFile:
        case currentApplicationFile:
        case hostApplicationPath:             return File ("/aquanode/AquanodeModular");
        default:                              return wasmFolder ("tmp");
    }
}

void MemoryMappedFile::openInternal (const File&, AccessMode, bool) { address = nullptr; range = {}; }
MemoryMappedFile::~MemoryMappedFile() {}

class WebInputStream::Pimpl
{
public:
    Pimpl (WebInputStream&, const URL&, bool) {}
    void withExtraHeaders (const String&) {}
    void withCustomRequestCommand (const String&) {}
    void withConnectionTimeout (int) {}
    void withNumRedirectsToFollow (int) {}
    StringPairArray getRequestHeaders() const { return {}; }
    StringPairArray getResponseHeaders() const { return {}; }
    int getStatusCode() const { return 0; }
    bool connect (WebInputStream::Listener*) { return false; }
    bool isError() const { return true; }
    void cancel() {}
    int64 getTotalLength() { return 0; }
    int read (void*, int) { return 0; }
    bool isExhausted() { return true; }
    int64 getPosition() { return 0; }
    bool setPosition (int64) { return false; }
};
bool File::copyInternal (const File& dest) const
{
    FileInputStream in (*this);
    if (! in.openedOk() || ! dest.deleteFile()) return false;
    {
        FileOutputStream out (dest);
        if (out.failedToOpen()) return false;
        if (out.writeFromInputStream (in, -1) == getSize()) return true;
    }
    dest.deleteFile();
    return false;
}
void File::findFileSystemRoots (Array<File>& destArray) { destArray.add (File ("/")); }
bool File::isHidden() const { return getFileName().startsWithChar ('.'); }
bool File::isSymbolicLink() const { return false; }
String File::getNativeLinkedTarget() const { return {}; }

class DirectoryIterator::NativeIterator::Pimpl
{
public:
    Pimpl (const File& directory, const String& wc)
        : parentDir (File::addTrailingSeparator (directory.getFullPathName())), wildCard (wc),
          dir (opendir (directory.getFullPathName().toUTF8())) {}
    ~Pimpl() { if (dir != nullptr) closedir (dir); }

    bool next (String& filenameFound, bool* isDir, bool* isHidden, int64* fileSize,
               Time* modTime, Time* creationTime, bool* isReadOnly)
    {
        if (dir == nullptr) return false;
        while (auto* de = readdir (dir))
        {
            const String name (CharPointer_UTF8 (de->d_name));
            if (name == "." || name == "..") continue;
            if (wildCard != "*" && ! name.matchesWildcard (wildCard, true)) continue;
            struct stat info {};
            const bool statOk = stat ((parentDir + name).toUTF8(), &info) == 0;
            if (isDir != nullptr) *isDir = statOk && S_ISDIR (info.st_mode);
            if (isHidden != nullptr) *isHidden = name.startsWithChar ('.');
            if (fileSize != nullptr) *fileSize = statOk ? (int64) info.st_size : 0;
            if (modTime != nullptr) *modTime = Time (statOk ? (int64) info.st_mtime * 1000 : 0);
            if (creationTime != nullptr) *creationTime = Time (statOk ? (int64) info.st_ctime * 1000 : 0);
            if (isReadOnly != nullptr) *isReadOnly = false;
            filenameFound = name;
            return true;
        }
        return false;
    }

private:
    String parentDir, wildCard;
    DIR* dir;
};

DirectoryIterator::NativeIterator::NativeIterator (const File& directory, const String& wildCardStr)
    : pimpl (new DirectoryIterator::NativeIterator::Pimpl (directory, wildCardStr)) {}
DirectoryIterator::NativeIterator::~NativeIterator() {}
bool DirectoryIterator::NativeIterator::next (String& filenameFound, bool* isDir, bool* isHidden, int64* fileSize,
                                              Time* modTime, Time* creationTime, bool* isReadOnly)
{
    return pimpl->next (filenameFound, isDir, isHidden, fileSize, modTime, creationTime, isReadOnly);
}
} // namespace juce
#include "../network/juce_WebInputStream.cpp"

#elif AQWEB_JUCE_PART == 2   // ---------------------------------------- juce_events: the message queue the host pumps
#include <deque>
/*  Aquanode Web: JUCE's message queue for WebAssembly. Single-threaded: posted
    messages wait in a queue that the host page pumps (juce_wasmPumpMessages)
    between audio blocks, so async callbacks run on the same thread as the audio. */
namespace juce
{
namespace
{
    std::deque<MessageManager::MessageBase::Ptr>& wasmQueue()
    {
        static std::deque<MessageManager::MessageBase::Ptr> q;
        return q;
    }
}

void MessageManager::doPlatformSpecificInitialisation() {}
void MessageManager::doPlatformSpecificShutdown() { wasmQueue().clear(); }

bool MessageManager::postMessageToSystemQueue (MessageManager::MessageBase* const message)
{
    wasmQueue().push_back (message);
    return true;
}

void MessageManager::broadcastMessage (const String&) {}

namespace detail
{
bool dispatchNextMessageOnSystemQueue (bool)
{
    auto& q = wasmQueue();
    if (q.empty())
        return false;
    auto m = q.front();
    q.pop_front();
    JUCE_TRY { m->messageCallback(); } JUCE_CATCH_EXCEPTION
    return true;
}
} // namespace detail

// the page calls this between blocks; runs at most maxMessages
int juce_wasmPumpMessages (int maxMessages)
{
    int n = 0;
    while (n < maxMessages && detail::dispatchNextMessageOnSystemQueue (true))
        ++n;
    return n;
}
} // namespace juce

#elif AQWEB_JUCE_PART == 3   // ---------------------------------------- juce_graphics: typefaces: Roboto, built in
/*  Aquanode Web: typefaces for the WebAssembly build. There are no system fonts, so the
    engine carries Roboto (Regular and Bold); any font a program loads from its own data
    works too. Shaping and outlines are JUCE's own (HarfBuzz). */
#include "juce_wasm_fonts.h"

namespace juce
{

class WasmTypeface final : public Typeface
{
public:
    static Ptr from (Span<const std::byte> blob, unsigned int index = 0)
    {
        auto face = FontStyleHelpers::getFaceForBlob ({ reinterpret_cast<const char*> (blob.data()), blob.size() }, index);

        if (face == nullptr)
            return {};

        HbFont hb { hb_font_create (face.get()), IncrementRef::no };
        hb_font_extents_t ext {};
        hb_font_get_h_extents (hb.get(), &ext);
        const auto upem = (float) jmax (1u, hb_face_get_upem (face.get()));
        const TypefaceVerticalMetrics metrics { (float) ext.ascender / upem, (float) -ext.descender / upem, (float) ext.line_gap / upem };
        return new WasmTypeface (std::make_unique<Native> (TypefaceNativeOptions { hb, metrics }));
    }

    Ptr createSystemFallback (const String&, const String&) const override { return {}; }
    Ptr cloneWithVariableSettings (Span<const FontVariableSetting>) const override { return {}; }
    const Native* getNativeDetails() const override { return native.get(); }

    static Ptr builtIn (bool bold)
    {
        static Ptr regular = from ({ reinterpret_cast<const std::byte*> (wasmfonts::robotoRegular), sizeof (wasmfonts::robotoRegular) });
        static Ptr heavy   = from ({ reinterpret_cast<const std::byte*> (wasmfonts::robotoBold), sizeof (wasmfonts::robotoBold) });
        return bold && heavy != nullptr ? heavy : regular;
    }

private:
    explicit WasmTypeface (std::unique_ptr<Native> n)
        : Typeface (n->getTypefaceName(), n->getTypefaceStyle()), native (std::move (n)) {}

    std::unique_ptr<Native> native;
};

static bool wantsBold (const Font& f) { return f.isBold() || f.getTypefaceStyle().containsIgnoreCase ("bold"); }

auto Typeface::createFromFontImpl (const Font& font) -> Ptr          { return WasmTypeface::builtIn (wantsBold (font)); }
auto Typeface::createFromDataImpl (Span<const std::byte> data) -> Ptr { return WasmTypeface::from (data); }
auto Typeface::findSystemTypeface() -> Ptr                            { return WasmTypeface::builtIn (false); }
void Typeface::scanFolderForFonts (const File&) {}

StringArray Font::findAllTypefaceNamesImpl()                   { return { "Roboto" }; }
StringArray Font::findAllTypefaceStylesImpl (const String&)    { return { "Regular", "Bold" }; }
Typeface::Ptr Font::Native::getDefaultPlatformTypefaceForFont (const Font& font) { return WasmTypeface::builtIn (wantsBold (font)); }

} // namespace juce

#elif AQWEB_JUCE_PART == 4   // ---------------------------------------- juce_gui_basics: windows, mouse, menus, file choosers, message boxes
/*  Aquanode Web: a headless gui_basics backend for WebAssembly. The engine runs
    without windows; the GUI classes exist so the code compiles and links, and the
    browser page draws the interface itself. */
namespace juce
{
class MouseCursor::PlatformSpecificHandle
{
public:
    PlatformSpecificHandle (const MouseCursor::StandardCursorType) {}
    PlatformSpecificHandle (const detail::CustomMouseCursorInfo&) {}
    static void showInWindow (PlatformSpecificHandle*, ComponentPeer*) {}
};

class Desktop::NativeDarkModeChangeDetectorImpl
{
public:
    NativeDarkModeChangeDetectorImpl() = default;
    bool isDarkModeEnabled() const noexcept { return true; }
};
std::unique_ptr<Desktop::NativeDarkModeChangeDetectorImpl> Desktop::createNativeDarkModeChangeDetectorImpl() { return std::make_unique<NativeDarkModeChangeDetectorImpl>(); }
bool Desktop::isDarkModeActive() const { return true; }

bool DragAndDropContainer::performExternalDragDropOfFiles (const StringArray&, bool, Component*, std::function<void()>) { return false; }
bool DragAndDropContainer::performExternalDragDropOfText (const String&, Component*, std::function<void()>) { return false; }
void LookAndFeel::playAlertSound() {}

// key codes (the same values the Android backend uses)
constexpr int extendedKeyModifier = 0x10000;
const int KeyPress::spaceKey                = ' ';
const int KeyPress::returnKey               = extendedKeyModifier + 2;
const int KeyPress::escapeKey               = extendedKeyModifier + 3;
const int KeyPress::backspaceKey            = extendedKeyModifier + 4;
const int KeyPress::leftKey                 = extendedKeyModifier + 5;
const int KeyPress::rightKey                = extendedKeyModifier + 6;
const int KeyPress::upKey                   = extendedKeyModifier + 7;
const int KeyPress::downKey                 = extendedKeyModifier + 8;
const int KeyPress::pageUpKey               = extendedKeyModifier + 9;
const int KeyPress::pageDownKey             = extendedKeyModifier + 10;
const int KeyPress::endKey                  = extendedKeyModifier + 11;
const int KeyPress::homeKey                 = extendedKeyModifier + 12;
const int KeyPress::deleteKey               = extendedKeyModifier + 13;
const int KeyPress::insertKey               = extendedKeyModifier + 14;
const int KeyPress::tabKey                  = extendedKeyModifier + 15;
const int KeyPress::F1Key                   = extendedKeyModifier + 16;
const int KeyPress::F2Key                   = extendedKeyModifier + 17;
const int KeyPress::F3Key                   = extendedKeyModifier + 18;
const int KeyPress::F4Key                   = extendedKeyModifier + 19;
const int KeyPress::F5Key                   = extendedKeyModifier + 20;
const int KeyPress::F6Key                   = extendedKeyModifier + 21;
const int KeyPress::F7Key                   = extendedKeyModifier + 22;
const int KeyPress::F8Key                   = extendedKeyModifier + 23;
const int KeyPress::F9Key                   = extendedKeyModifier + 24;
const int KeyPress::F10Key                  = extendedKeyModifier + 25;
const int KeyPress::F11Key                  = extendedKeyModifier + 26;
const int KeyPress::F12Key                  = extendedKeyModifier + 27;
const int KeyPress::F13Key                  = extendedKeyModifier + 28;
const int KeyPress::F14Key                  = extendedKeyModifier + 29;
const int KeyPress::F15Key                  = extendedKeyModifier + 30;
const int KeyPress::F16Key                  = extendedKeyModifier + 31;
const int KeyPress::F17Key                  = extendedKeyModifier + 32;
const int KeyPress::F18Key                  = extendedKeyModifier + 33;
const int KeyPress::F19Key                  = extendedKeyModifier + 34;
const int KeyPress::F20Key                  = extendedKeyModifier + 35;
const int KeyPress::F21Key                  = extendedKeyModifier + 36;
const int KeyPress::F22Key                  = extendedKeyModifier + 37;
const int KeyPress::F23Key                  = extendedKeyModifier + 38;
const int KeyPress::F24Key                  = extendedKeyModifier + 39;
const int KeyPress::F25Key                  = extendedKeyModifier + 40;
const int KeyPress::F26Key                  = extendedKeyModifier + 41;
const int KeyPress::F27Key                  = extendedKeyModifier + 42;
const int KeyPress::F28Key                  = extendedKeyModifier + 43;
const int KeyPress::F29Key                  = extendedKeyModifier + 44;
const int KeyPress::F30Key                  = extendedKeyModifier + 45;
const int KeyPress::F31Key                  = extendedKeyModifier + 46;
const int KeyPress::F32Key                  = extendedKeyModifier + 47;
const int KeyPress::F33Key                  = extendedKeyModifier + 48;
const int KeyPress::F34Key                  = extendedKeyModifier + 49;
const int KeyPress::F35Key                  = extendedKeyModifier + 50;
const int KeyPress::numberPad0              = extendedKeyModifier + 51;
const int KeyPress::numberPad1              = extendedKeyModifier + 52;
const int KeyPress::numberPad2              = extendedKeyModifier + 53;
const int KeyPress::numberPad3              = extendedKeyModifier + 54;
const int KeyPress::numberPad4              = extendedKeyModifier + 55;
const int KeyPress::numberPad5              = extendedKeyModifier + 56;
const int KeyPress::numberPad6              = extendedKeyModifier + 57;
const int KeyPress::numberPad7              = extendedKeyModifier + 58;
const int KeyPress::numberPad8              = extendedKeyModifier + 59;
const int KeyPress::numberPad9              = extendedKeyModifier + 60;
const int KeyPress::numberPadAdd            = extendedKeyModifier + 61;
const int KeyPress::numberPadSubtract       = extendedKeyModifier + 62;
const int KeyPress::numberPadMultiply       = extendedKeyModifier + 63;
const int KeyPress::numberPadDivide         = extendedKeyModifier + 64;
const int KeyPress::numberPadSeparator      = extendedKeyModifier + 65;
const int KeyPress::numberPadDecimalPoint   = extendedKeyModifier + 66;
const int KeyPress::numberPadEquals         = extendedKeyModifier + 67;
const int KeyPress::numberPadDelete         = extendedKeyModifier + 68;
const int KeyPress::playKey                 = extendedKeyModifier + 69;
const int KeyPress::stopKey                 = extendedKeyModifier + 70;
const int KeyPress::fastForwardKey          = extendedKeyModifier + 71;
const int KeyPress::rewindKey               = extendedKeyModifier + 72;


//==============================================================================
// What the page does for the engine: file choosers, pop-up menus and message
// boxes become events the page answers (the bridge drains them with
// juce_wasmTakeEvents and replies with juce_wasmFinishChooser / juce_wasmFinishMenu).
static StringArray& wasmEvents() { static StringArray e; return e; }
static int& wasmSerial() { static int n = 0; return n; }
static String wasmJson (const var& v) { return JSON::toString (v, true); }
static var wasmObj() { return var (new DynamicObject()); }
static void wasmPut (var& o, const char* k, const var& v) { o.getDynamicObject()->setProperty (k, v); }

StringArray juce_wasmTakeEvents() { auto e = wasmEvents(); wasmEvents().clear(); return e; }

// ---- FileChooser: the page's file input (open) or a download (save)
class FileChooser::Native final : public FileChooser::Pimpl
{
public:
    Native (FileChooser& o, int f) : owner (o), flags (f) {}
    ~Native() override { if (current() == this) current() = nullptr; }

    void launch() override
    {
        if (current() != nullptr && current() != this) current()->finish ({});   // one at a time
        current() = this;
        serial = ++wasmSerial();
        auto e = wasmObj();
        wasmPut (e, "type", "chooser"); wasmPut (e, "serial", serial);
        wasmPut (e, "save", (flags & FileBrowserComponent::saveMode) != 0);
        wasmPut (e, "multiple", (flags & FileBrowserComponent::canSelectMultipleItems) != 0);
        wasmPut (e, "dirs", (flags & FileBrowserComponent::canSelectDirectories) != 0
                             && (flags & FileBrowserComponent::canSelectFiles) == 0);
        wasmPut (e, "title", owner.title);
        wasmPut (e, "filters", owner.filters);
        wasmPut (e, "name", owner.startingFile.getFileName());
        wasmEvents().add (wasmJson (e));
    }
    void runModally() override { launch(); }

    void finish (const Array<URL>& r)
    {
        auto& o = owner;
        if (current() == this) current() = nullptr;
        o.finished (r);    // destroys this
    }

    static Native*& current() { static Native* c = nullptr; return c; }
    FileChooser& owner;
    int flags, serial = 0;
};

bool FileChooser::isPlatformDialogAvailable() { return true; }
std::shared_ptr<FileChooser::Pimpl> FileChooser::showPlatformDialog (FileChooser& owner, int flags, FilePreviewComponent*)
{
    return std::make_shared<Native> (owner, flags);
}

void juce_wasmFinishChooser (int serial, const StringArray& paths)
{
    auto* c = FileChooser::Native::current();
    if (c == nullptr || c->serial != serial) return;
    Array<URL> urls;
    for (auto& p : paths) urls.add (URL (File (p)));
    c->finish (urls);
}

// ---- PopupMenu: the page shows it and answers with the chosen item's path ("2/0/5")
struct WasmMenu
{
    PopupMenu menu;
    std::unique_ptr<ModalComponentManager::Callback> callback;
    int serial = 0;
};
static std::unique_ptr<WasmMenu>& wasmMenu() { static std::unique_ptr<WasmMenu> m; return m; }

static var wasmMenuJson (const PopupMenu& m)
{
    Array<var> items;
    for (PopupMenu::MenuItemIterator it (m); it.next();)
    {
        auto& i = it.getItem();
        auto o = wasmObj();
        if (i.isSeparator) wasmPut (o, "sep", true);
        else
        {
            wasmPut (o, "text", i.text);
            if (i.isSectionHeader) wasmPut (o, "header", true);
            if (! i.isEnabled) wasmPut (o, "off", true);
            if (i.isTicked) wasmPut (o, "tick", true);
            if (i.subMenu != nullptr) wasmPut (o, "sub", wasmMenuJson (*i.subMenu));
        }
        items.add (o);
    }
    return items;
}

void juce_wasmShowMenu (const PopupMenu& m, ModalComponentManager::Callback* cb)
{
    std::unique_ptr<ModalComponentManager::Callback> owned (cb);
    if (auto& old = wasmMenu(); old != nullptr)
    {
        auto prev = std::move (old);
        if (prev->callback != nullptr) prev->callback->modalStateFinished (0);
    }
    auto w = std::make_unique<WasmMenu>();
    w->menu = m; w->callback = std::move (owned); w->serial = ++wasmSerial();
    auto e = wasmObj();
    wasmPut (e, "type", "menu"); wasmPut (e, "serial", w->serial); wasmPut (e, "items", wasmMenuJson (w->menu));
    wasmEvents().add (wasmJson (e));
    wasmMenu() = std::move (w);
}

void juce_wasmFinishMenu (int serial, const String& path)
{
    auto& cur = wasmMenu();
    if (cur == nullptr || cur->serial != serial) return;
    auto w = std::move (cur);
    int result = 0;
    std::function<void()> action;
    if (path.isNotEmpty())
    {
        const PopupMenu* m = &w->menu;
        const PopupMenu::Item* chosen = nullptr;
        for (auto& part : StringArray::fromTokens (path, "/", ""))
        {
            if (m == nullptr) { chosen = nullptr; break; }
            int n = part.getIntValue(), k = 0;
            chosen = nullptr;
            for (PopupMenu::MenuItemIterator it (*m); it.next(); ++k)
                if (k == n) { chosen = &it.getItem(); break; }
            if (chosen == nullptr) break;
            m = chosen->subMenu.get();
        }
        if (chosen != nullptr && chosen->isEnabled && ! chosen->isSeparator && chosen->subMenu == nullptr)
        {
            result = chosen->itemID;
            action = chosen->action;
        }
    }
    if (action) action();
    if (w->callback != nullptr) w->callback->modalStateFinished (result);
}

// ---- message boxes: shown by the page as a note; answered with the first button
namespace detail
{
    struct WasmMessageBox final : public ScopedMessageBoxInterface
    {
        explicit WasmMessageBox (const MessageBoxOptions& o) : options (o) {}
        void post()
        {
            auto e = wasmObj();
            wasmPut (e, "type", "message"); wasmPut (e, "title", options.getTitle()); wasmPut (e, "text", options.getMessage());
            wasmEvents().add (wasmJson (e));
        }
        void runAsync (std::function<void (std::optional<int>)> f) override
        {
            post();
            const int answer = options.getNumButtons() > 1 ? 1 : 0;
            MessageManager::callAsync ([f, answer] { if (f) f (answer); });
        }
        std::optional<int> runSync() override { post(); return options.getNumButtons() > 1 ? 1 : 0; }
        void close() override {}
        MessageBoxOptions options;
    };
    std::unique_ptr<ScopedMessageBoxInterface> ScopedMessageBoxInterface::create (const MessageBoxOptions& options)
    {
        return std::make_unique<WasmMessageBox> (options);
    }

    Image WindowingHelpers::createIconForFile (const File&) { return {}; }
}

// ---- the rest of what a window system would answer
ImagePixelData::Ptr NativeImageType::create (Image::PixelFormat format, int width, int height, bool clearImage) const
{
    return SoftwareImageType().create (format, width, height, clearImage);
}
bool WindowUtils::areThereAnyAlwaysOnTopWindows() { return false; }
static String& wasmClipboard() { static String s; return s; }
void SystemClipboard::copyTextToClipboard (const String& t) { wasmClipboard() = t; }
String SystemClipboard::getTextFromClipboard() { return wasmClipboard(); }
void MouseInputSource::setRawMousePosition (Point<float>) {}
Point<float> MouseInputSource::getCurrentRawMousePosition() { return {}; }
bool KeyPress::isKeyCurrentlyDown (int) { return false; }
void Desktop::setKioskComponent (Component*, bool, bool) {}
double Desktop::getDefaultMasterScale() { return 1.0; }
void Desktop::setScreenSaverEnabled (bool) {}
bool Desktop::canUseSemiTransparentWindows() noexcept { return true; }
void Displays::findDisplays (const Desktop&)
{
    Display d;
    d.isMain = true; d.scale = 1.0; d.dpi = 96.0;
    d.logicalBounds = d.userBounds = Rectangle<float> (0, 0, 1280, 800);
    d.physicalBounds = Rectangle<int> (0, 0, 1280, 800);
    displays.add (d);
}

//==============================================================================
// Windows: each top-level component (a module's card panel, a plugin's window,
// a pop-up the panel opens) gets a peer that paints into an image the page shows,
// and takes the mouse, wheel and key events the page passes on.
class WasmPeer final : public ComponentPeer
{
public:
    WasmPeer (Component& c, int flags) : ComponentPeer (c, flags), bounds (c.getBounds())
    {
        serial = ++wasmSerial();
        dirty = bounds.withZeroOrigin();
        all().add (this);
    }
    ~WasmPeer() override { all().removeFirstMatchingValue (this); }

    void* getNativeHandle() const override { return (void*) this; }
    void setVisible (bool v) override { visible = v; }
    void setTitle (const String&) override {}
    void setBounds (const Rectangle<int>& r, bool) override
    {
        const bool resized = r.getWidth() != bounds.getWidth() || r.getHeight() != bounds.getHeight();
        bounds = r;
        handleMovedOrResized();
        if (resized) dirty = bounds.withZeroOrigin();
    }
    Rectangle<int> getBounds() const override { return bounds; }
    Point<float> localToGlobal (Point<float> p) override { return p + bounds.getPosition().toFloat(); }
    Point<float> globalToLocal (Point<float> p) override { return p - bounds.getPosition().toFloat(); }
    using ComponentPeer::localToGlobal;
    using ComponentPeer::globalToLocal;
    void setMinimised (bool) override {}
    bool isMinimised() const override { return false; }
    bool isShowing() const override { return visible; }
    void setFullScreen (bool) override {}
    bool isFullScreen() const override { return false; }
    void setIcon (const Image&) override {}
    bool contains (Point<int> p, bool) const override { return bounds.withZeroOrigin().contains (p); }
    OptionalBorderSize getFrameSizeIfPresent() const override { return {}; }
    BorderSize<int> getFrameSize() const override { return {}; }
    bool setAlwaysOnTop (bool) override { return true; }
    void toFront (bool) override { handleBroughtToFront(); }
    void toBehind (ComponentPeer*) override {}
    bool isFocused() const override { return focused; }
    void grabFocus() override { if (! focused) { focused = true; handleFocusGain(); } }
    void repaint (const Rectangle<int>& area) override { dirty = dirty.getUnion (area.getIntersection (bounds.withZeroOrigin())); }
    void performAnyPendingRepaintsNow() override {}
    void setAlpha (float) override {}
    StringArray getAvailableRenderingEngines() override { return { "Software Renderer" }; }
    void textInputRequired (Point<int>, TextInputTarget&) override {}

    static Array<WasmPeer*>& all() { static Array<WasmPeer*> a; return a; }

    Rectangle<int> bounds, dirty;
    bool visible = true, focused = false;
    int serial = 0;
};

ComponentPeer* Component::createNewPeer (const DesktopWindowOptions& options)
{
    return new WasmPeer (*this, options.getStyleFlags());
}

bool detail::MouseInputSourceList::addSource()
{
    addSource (sources.size(), MouseInputSource::InputSourceType::mouse);
    return true;
}
bool detail::MouseInputSourceList::canUseTouch() const { return true; }
Desktop::DisplayOrientation Desktop::getCurrentOrientation() const { return upright; }
void Desktop::allowedOrientationsChanged() {}

// what has changed in the peer since the last call (or all of it), at a scale, as RGBA rows (not premultiplied)
bool juce_wasmPeerRender (ComponentPeer* peer, float scale, bool full, MemoryBlock& out, Rectangle<int>& area)
{
    auto* p = dynamic_cast<WasmPeer*> (peer);
    if (p == nullptr) return false;
    const auto whole = p->bounds.withZeroOrigin();
    area = (full ? whole : p->dirty.getIntersection (whole));
    p->dirty = {};
    if (area.isEmpty()) return false;
    const int w = jmax (1, roundToInt ((float) area.getRight() * scale) - roundToInt ((float) area.getX() * scale));
    const int h = jmax (1, roundToInt ((float) area.getBottom() * scale) - roundToInt ((float) area.getY() * scale));
    Image img (Image::ARGB, w, h, true, SoftwareImageType());
    {
        LowLevelGraphicsSoftwareRenderer g (img);
        g.addTransform (AffineTransform::translation ((float) -area.getX(), (float) -area.getY()).scaled (scale));
        g.clipToRectangle (area);
        p->handlePaint (g);
    }
    out.setSize ((size_t) (w * h * 4));
    auto* dst = static_cast<uint8*> (out.getData());
    const Image::BitmapData bd (img, Image::BitmapData::readOnly);
    for (int y = 0; y < h; ++y)
    {
        auto* row = reinterpret_cast<const PixelARGB*> (bd.getLinePointer (y));
        for (int x = 0; x < w; ++x, dst += 4)
        {
            auto c = row[x];
            c.unpremultiply();
            dst[0] = c.getRed(); dst[1] = c.getGreen(); dst[2] = c.getBlue(); dst[3] = c.getAlpha();
        }
    }
    return true;
}

// the page's pointer: kind 0 down, 1 move or drag, 2 up, 3 wheel, 4 left the panel; mods: 1 shift, 2 ctrl,
// 4 alt, 8 right button
void juce_wasmPeerMouse (ComponentPeer* peer, int kind, float x, float y, int mods, float wx, float wy, int touchIndex, bool touch)
{
    if (peer == nullptr) return;
    int flags = 0;
    if (mods & 1) flags |= ModifierKeys::shiftModifier;
    if (mods & 2) flags |= ModifierKeys::ctrlModifier;
    if (mods & 4) flags |= ModifierKeys::altModifier;
    static int buttons = 0;
    if (kind == 0) buttons = (mods & 8) ? ModifierKeys::rightButtonModifier : ModifierKeys::leftButtonModifier;
    if (kind == 2 || kind == 4) buttons = 0;
    const ModifierKeys m (flags | buttons);
    ModifierKeys::currentModifiers = m;
    const auto type = touch ? MouseInputSource::InputSourceType::touch : MouseInputSource::InputSourceType::mouse;
    const auto time = Time::currentTimeMillis();
    if (kind == 3)
    {
        MouseWheelDetails d; d.deltaX = wx; d.deltaY = wy; d.isReversed = false; d.isSmooth = false; d.isInertial = false;
        peer->handleMouseWheel (type, { x, y }, time, d, touchIndex);
        return;
    }
    const Point<float> pos = kind == 4 ? Point<float> (-10000.0f, -10000.0f) : Point<float> (x, y);
    peer->handleMouseEvent (type, pos, m, MouseInputSource::defaultPressure, MouseInputSource::defaultOrientation, time, {}, touchIndex);
}

// a key the page passes on while a panel has the keyboard
bool juce_wasmPeerKey (ComponentPeer* peer, int keyCode, int mods, juce_wchar ch)
{
    if (peer == nullptr) return false;
    int flags = 0;
    if (mods & 1) flags |= ModifierKeys::shiftModifier;
    if (mods & 2) flags |= ModifierKeys::ctrlModifier | ModifierKeys::commandModifier;
    if (mods & 4) flags |= ModifierKeys::altModifier;
    ModifierKeys::currentModifiers = ModifierKeys (flags);
    return peer->handleKeyPress (KeyPress (keyCode, ModifierKeys (flags), ch));
}

// the top-level windows a panel opened itself (a callout, an alert, a plugin's own pop-up)
Array<ComponentPeer*> juce_wasmPeers() { Array<ComponentPeer*> a; for (auto* p : WasmPeer::all()) a.add (p); return a; }
}

#endif
