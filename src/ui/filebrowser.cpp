/****************************************************************************
 * libwiigui Template
 * Tantric 2009
 *
 * filebrowser.cpp
 *
 * Generic file routines - reading, writing, browsing
 ***************************************************************************/

#include <gccore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wiiuse/wpad.h>
#include <sys/dir.h>
#include <malloc.h>
#include <strings.h>

#include "filebrowser.h"
#include "main.h"
#include "menu.h"
#include "gui_lock.h"
#include "safety.h"

BROWSERINFO browser;
BROWSERENTRY * browserList = NULL; // list of files/folders in browser

char rootdir[10];
char fullpath[MAXPATHLEN];

/****************************************************************************
 * ResetBrowser()
 * Clears the file browser memory, and allocates one initial entry
 ***************************************************************************/
void ResetBrowser()
{
    GuiScopedLock lock;
	browser.numEntries = 0;
	browser.selIndex = 0;
	browser.pageIndex = 0;

	// Clear any existing values
	if(browserList != NULL)
	{
		free(browserList);
		browserList = NULL;
	}
	// set aside space for 1 entry
	browserList = (BROWSERENTRY *)malloc(sizeof(BROWSERENTRY));
    if (browserList) memset(browserList, 0, sizeof(BROWSERENTRY));
}

/****************************************************************************
 * UpdateDirName()
 * Update curent directory name for file browser
 ***************************************************************************/
int UpdateDirName()
{
    if (!browserList || browser.selIndex < 0 || browser.selIndex >= browser.numEntries) return -1;
	int size=0;
	char * test;
	char temp[1024];

	/* current directory doesn't change */
	if (strcmp(browserList[browser.selIndex].filename,".") == 0)
	{
		return 0;
	}
	/* go up to parent directory */
	else if (strcmp(browserList[browser.selIndex].filename,"..") == 0)
	{
		/* determine last subdirectory namelength */
		sprintf(temp,"%s",browser.dir);
		test = strtok(temp,"/");
		while (test != NULL)
		{
			size = strlen(test);
			test = strtok(NULL,"/");
		}

		/* remove last subdirectory name */
		size = strlen(browser.dir) - size - 1;
        if (size < 1) size = 1;
        browser.dir[size] = 0;

		return 1;
	}
	/* Open a directory */
	else
	{
		/* test new directory namelength */
        if ((strlen(rootdir)+strlen(browser.dir)+1+strlen(browserList[browser.selIndex].filename)) < MAXPATHLEN)
		{
			/* update current directory name */
			if(strlen(browser.dir) > 1)
                snprintf(temp, sizeof(temp), "%s/%s",browser.dir, browserList[browser.selIndex].filename);
            else snprintf(temp, sizeof(temp), "/%s",browserList[browser.selIndex].filename);
            if (!wbl::copyString(browser.dir, sizeof(browser.dir), temp)) return -1;

			return 1;
		}
		else
		{
			return -1;
		}
	}
}

/****************************************************************************
 * FileSortCallback
 *
 * Quick sort callback to sort file entries with the following order:
 *   .
 *   ..
 *   <dirs>
 *   <files>
 ***************************************************************************/
int FileSortCallback(const void *f1, const void *f2)
{
    if (f1 == f2 || !strcmp(static_cast<const BROWSERENTRY *>(f1)->filename,
                            static_cast<const BROWSERENTRY *>(f2)->filename)) return 0;
	/* Special case for implicit directories */
	if(((BROWSERENTRY *)f1)->filename[0] == '.' || ((BROWSERENTRY *)f2)->filename[0] == '.')
	{
		if(strcmp(((BROWSERENTRY *)f1)->filename, ".") == 0) { return -1; }
		if(strcmp(((BROWSERENTRY *)f2)->filename, ".") == 0) { return 1; }
		if(strcmp(((BROWSERENTRY *)f1)->filename, "..") == 0) { return -1; }
		if(strcmp(((BROWSERENTRY *)f2)->filename, "..") == 0) { return 1; }
	}

	/* If one is a file and one is a directory the directory is first. */
	if(((BROWSERENTRY *)f1)->isdir && !(((BROWSERENTRY *)f2)->isdir)) return -1;
	if(!(((BROWSERENTRY *)f1)->isdir) && ((BROWSERENTRY *)f2)->isdir) return 1;

	return strcasecmp(((BROWSERENTRY *)f1)->filename, ((BROWSERENTRY *)f2)->filename);
}

/***************************************************************************
 * Browse subdirectories
 **************************************************************************/
int
ParseDirectory()
{
    GuiScopedLock lock;
	DIR *dir = NULL;
	char fulldir[MAXPATHLEN];
	struct dirent *entry;

	// reset browser
    ResetBrowser();
    if (!browserList) return -1;

	// open the directory
	snprintf(fulldir, sizeof(fulldir), "%s%s", rootdir, browser.dir); // add currentDevice to path
	dir = opendir(fulldir);

	// if we can't open the dir, try opening the root dir
	if (dir == NULL)
	{
		sprintf(browser.dir,"/");
		dir = opendir(rootdir);
		if (dir == NULL)
		{
			return -1;
		}
	}

	// index files/folders
	int entryNum = 0;

    while((entry = readdir(dir)))
    {
        if (entryNum >= 1024) break;
		if(strcmp(entry->d_name,".") == 0)
			continue;

		BROWSERENTRY * newBrowserList = (BROWSERENTRY *)realloc(browserList, (entryNum+1) * sizeof(BROWSERENTRY));

		if(!newBrowserList) // failed to allocate required memory
		{
			closedir(dir);
			ResetBrowser();
			browser.numEntries = 0;
			return -1;
		}
		else
		{
			browserList = newBrowserList;
		}
		memset(&(browserList[entryNum]), 0, sizeof(BROWSERENTRY)); // clear the new entry

		strncpy(browserList[entryNum].filename, entry->d_name, MAXJOLIET);

		if(strcmp(entry->d_name,"..") == 0)
		{
			sprintf(browserList[entryNum].displayname, "Up One Level");
			browserList[entryNum].isdir = 1; // flag this as a dir
		}
		else
		{
			strncpy(browserList[entryNum].displayname, entry->d_name, MAXDISPLAY);	// crop name for display

			if(entry->d_type==DT_DIR)
				browserList[entryNum].isdir = 1; // flag this as a dir
		}

		entryNum++;
	}

	// close directory
	closedir(dir);

	// Sort the file list (entryNum >= 0 here; alloc failure returns early)
	if(entryNum > 0 && browserList)
		qsort(browserList, (size_t)entryNum, sizeof(BROWSERENTRY), FileSortCallback);

	browser.numEntries = entryNum;
	return entryNum;
}

/****************************************************************************
 * BrowserChangeFolder
 *
 * Update current directory and set new entry list if directory has changed
 ***************************************************************************/
int BrowserChangeFolder()
{
    GuiScopedLock lock;
    if(UpdateDirName() <= 0)
		return -1;

	return ParseDirectory();
}

/****************************************************************************
 * BrowseDevice
 * Displays a list of files on the selected device
 ***************************************************************************/
int BrowseDevice(int dev)
{
    GuiScopedLock lock;
    if (dev < SD || dev > USB) return -1;
	sprintf(browser.dir, "/");
	sprintf(rootdir, "%s:/", DeviceName[dev]);
	return ParseDirectory();
}

/****************************************************************************
 * OpenDefault
 * Open default download folder
 ***************************************************************************/
int OpenDefaultFolder()
{
    GuiScopedLock lock;
    if (!wbl::storagePath(Settings.UserFolder)) return -1;
    snprintf(rootdir, sizeof(rootdir), "%s", !strncmp(Settings.UserFolder, "usb:/", 5) ? "usb:/" : "sd:/");
    char *path = strchr(Settings.UserFolder, '/');
    if (!path || !wbl::copyString(browser.dir, sizeof(browser.dir), path)) return -1;
	ParseDirectory(); // Parse default directory
	return browser.numEntries;
}
