/****************************************************************************
 * libwiigui Template
 * Tantric 2009
 * modified by gave92
 *
 * WiiBrowser
 * main.cpp
 ***************************************************************************/

#include <gccore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ogcsys.h>
#include <unistd.h>
#include <wiiuse/wpad.h>
#include <fat.h>
#include <dirent.h>

#include "video.h"
#include "audio.h"
#include "menu.h"
#include "gettext.h"
#include "liste.h"
#include "input.h"
#include "filelist.h"
#include "main.h"

#include "FreeTypeGX.h"
#include "config.h"
#include "fileop.h"
#include "crash.h"
#include "devmount.h"
#include "networkop.h"

#ifdef MPLAYER

#include "input.h"
#include "osdep/gx_supp.h"

extern char MPLAYER_DATADIR[512];
extern char MPLAYER_CONFDIR[512];
extern char MPLAYER_LIBDIR[512];
extern char MPLAYER_CSSDIR[512];

// MPlayer threads
#define MPLAYER_STACKSIZE (512*1024)
#define CACHE_STACKSIZE (32*1024)
static lwp_t mthread = LWP_THREAD_NULL;
static lwp_t cthread = LWP_THREAD_NULL;
static u8 cachestack[CACHE_STACKSIZE] ATTRIBUTE_ALIGN (32);

static void *
mplayerthread (void *arg)
{
    mplayer_main();
    return NULL;
}

extern "C" {
    extern void *mplayercachethread(void *arg);

    void SuspendCacheThread()
    {
        LWP_SuspendThread(cthread);
    }
    void ResumeCacheThread()
    {
        LWP_ResumeThread(cthread);
    }
    bool CacheThreadSuspended()
    {
        if(LWP_ThreadIsSuspended(cthread))
            return true;
        return false;
    }
}

bool InitMPlayer()
{
    u8 *mplayerstack;
    char *AppPath = Settings.AppPath;

    static bool init = false;
    if(init) return true;

    if(AppPath[0] == 0)
        return false;

    // check if subtitle font file exists
    struct stat st;
    char filepath[1024];
    sprintf(filepath, "%s/subfont.ttf", AppPath);

    bool subtitleFontFound;
    if(stat(filepath, &st) == 0)
        subtitleFontFound = true;

    sprintf(MPLAYER_DATADIR,"%s",AppPath);
    sprintf(MPLAYER_CONFDIR,"%s",AppPath);
    sprintf(MPLAYER_LIBDIR,"%s",AppPath);
    sprintf(MPLAYER_CSSDIR,"%s/css",AppPath);
    DIR *dir = opendir(MPLAYER_CSSDIR);

    if(!dir && mkdir(MPLAYER_CSSDIR, 0777) != 0)
        sprintf(MPLAYER_CSSDIR, "off");
    else if(dir)
        closedir(dir);

    setenv("HOME", MPLAYER_DATADIR, 1);
    setenv("DVDCSS_CACHE", MPLAYER_CSSDIR, 1);
    setenv("DVDCSS_METHOD", "key", 1);
    setenv("DVDCSS_VERBOSE", "0", 1);
    setenv("DVDREAD_VERBOSE", "0", 1);
    setenv("DVDCSS_RAW_DEVICE", "/dev/di", 1);

    // create mplayer thread
    mplayerstack=(u8*)(memalign(32,MPLAYER_STACKSIZE*sizeof(u8)));
    if(!mplayerstack) return false;
    memset(mplayerstack,0,MPLAYER_STACKSIZE*sizeof(u8));
    if(LWP_CreateThread (&mthread, mplayerthread, NULL, mplayerstack, MPLAYER_STACKSIZE, 68) != 0) {
        free(mplayerstack);
        mplayerstack = NULL;
        return false;
    }

    init = true;
    return true;
}

void LoadMPlayerFile(char *loadedFile)
{
    controlledbygui = 2; // signal any previous file to end
    char *partitionlabel = NULL;

    // wait for previous file to end
    while(controlledbygui == 2)
        usleep(100);

    // set new file to load
    ShowAction("Loading...");
    wiiLoadFile(loadedFile, partitionlabel);

    while(controlledbygui != 0)
        usleep(100);
}

void ResumeMPlayerFile()
{
    controlledbygui = 0;
}

void StopMPlayerFile()
{
    controlledbygui = 2; // signal any previous file to end
}

extern "C" {
    void SetMPlayerSettings()
    {
        GX_SetScreenPos(0, 0, 0.8, 0.8);

        wiiSetAutoResume(1);
        wiiSetVolume(50);
        wiiSetSeekBackward(10);
        wiiSetSeekForward(30);

        wiiSetCacheFill(30);
        wiiSetOnlineCacheFill(20);
        wiiSetProperty(MP_CMD_FRAMEDROPPING, FRAMEDROPPING_AUTO);

        wiiSetProperty(MP_CMD_AUDIO_DELAY, 0);
        wiiSetProperty(MP_CMD_SUB_VISIBILITY, 0);
    }
}

#endif

SSettings Settings;
volatile int ExitRequested = 0;
volatile int ExitAccepted = 0;
bool SessionInitialized = false;
static bool settingsLoaded = false;

void ExitApp()
{
    static bool exiting = false;
    if (exiting) return;
    exiting = true;
    ExitAccepted = true;
    StopGUIThreads();
    if (settingsLoaded && MountManager_IsInserted(Settings.BootDevice)) {
        Settings.Save(1);
        if (SessionInitialized) DumpList(history);
    }
    FreeHistory(history);
    history = NULL;
    ShutoffRumble();
    ShutdownAudio();
    Cleanup();
    ClearFontData();
    DeinitGUIThreads();
    StopGX();
    StopNetwork();
    // Flush + unmount FAT before power-off/return-to-menu so an interrupted
    // write cannot corrupt SD/USB.
    fflush(NULL);
    MountManager_Deinit();
    WPAD_Shutdown();
    u8 resetType = HWButton;
    HWButton = 0;
    if (resetType)
        SYS_ResetSystem(resetType, 0, 0);
    exit(0);
}

volatile u8 HWButton = 0;
void WiiResetPressed(u32 irq, void *ctx)
{
    (void)irq;
    (void)ctx;
    HWButton = SYS_RETURNTOMENU;
}
void WiiPowerPressed()
{
    HWButton = SYS_POWEROFF;
}
void WiimotePowerPressed(s32 chan)
{
    (void)chan;
    HWButton = SYS_POWEROFF;
}

void WaitExit()
{
    // Graceful idle: suspend instead of 100% spin; allow reset/power callbacks to exit via ExitApp
    while(true)
    {
        usleep(100000);
        if(HWButton) ExitApp();
    }
}

int main(int argc, char *argv[])
{
    SYS_SetResetCallback(WiiResetPressed);
    SYS_SetPowerCallback(WiiPowerPressed);

    InitVideo(); // Initialize video
    SetupPads(); // Initialize input
    // Register Wiimote power callback AFTER WPAD_Init() so WPAD_Init does not clear it.
    WPAD_SetPowerButtonCallback(WiimotePowerPressed);
    InitAudio(); // Initialize audio
    MountManager_Init();

    #ifdef MPLAYER
    u32 size = ( (1024*MAX_HEIGHT)+((MAX_WIDTH-1024)*MAX_HEIGHT) + (1024*(MAX_HEIGHT/2)*2) ) + // textures
               (vmode->fbWidth * vmode->efbHeight * 4) + // videoScreenshot
               (32*1024); // padding
    #endif

    if (!InitVideo2()) {
        ShutdownAudio();
        MountManager_Deinit();
        WPAD_Shutdown();
        return 1;
    }
    InitFreeType(); // Initialize font system
    InitGUIThreads();
    if (ExitAccepted) { ExitApp(); return 1; }

    #ifdef MPLAYER
    // mplayer cache thread
    GX_AllocTextureMemory();

    memset(cachestack,0,CACHE_STACKSIZE*sizeof(u8));
    LWP_CreateThread(&cthread, mplayercachethread, NULL, cachestack, CACHE_STACKSIZE, 70);
    usleep(200);
    #endif

    if (argc > 0) Settings.SetAppPath(argv[0]);
    Settings.Load();
    settingsLoaded = true;
    if(argc > 1)
        Settings.SetStartPage(argv[1]);

    if(chdir(Settings.AppPath) != 0) // set working directory
        save_mem("CHDIR failed");

    LoadLanguage();
    Crash_Init();

    ResetVideo_Menu();
    MainMenu(MENU_SPLASH);
    ExitApp();
    return 0;
}
