/*

Directory Opus 5
AxRT (Linux) port: texts of the settings editor

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef CONFIGOPUS_LINUX_H
#define CONFIGOPUS_LINUX_H

#ifdef DOPUS_AXRT
	// Texts of the editor on Linux that the catalog does not have; string_data.c
	// adds them to the built-in texts
	#define MSG_LINUX_TERMINAL_HINT 9000  // Environment, Terminal: empty command
	#define MSG_LINUX_TERMINAL_KEEP 9001  // Environment, Terminal: keep open
	#define MSG_LINUX_DESKTOP_FONTS 9002  // Environment, Lister Display: the fonts of the desktop
	#define MSG_LINUX_DESKTOP_FRAMES 9003  // Environment, Lister Display: the window frames of the desktop
	#define MSG_LINUX_NAME_ROWS 9004	   // Environment, Lister Display: most rows of a long name
	#define MSG_LINUX_SIZE_UNITS 9005	   // Environment, Lister Display: sizes in KB, MB, GB...
	#define MSG_LINUX_MAIN_BUSY 29002
	#define MSG_LINUX_DESKTOP_LAYOUT 29004
	#define MSG_LINUX_DESKTOP_BORDER 29005
	#define MSG_LINUX_DESKTOP_REMAP 29006
	#define MSG_LINUX_LISTER_LAYOUT 29007
	#define MSG_LINUX_LISTER_BORDER 29008
	#define MSG_LINUX_LISTER_REMAP 29009
	#define MSG_LINUX_REQUESTER_LAYOUT 29010
	#define MSG_LINUX_REQUESTER_BORDER 29011
	#define MSG_LINUX_REQUESTER_REMAP 29012
	#define MSG_LINUX_USER_COLOUR 29013
	#define MSG_LINUX_CUSTOM_COLOUR 29014
	#define MSG_LINUX_COLOUR_PEN 29015
	#define MSG_LINUX_ICON_DESKTOP 29016
	#define MSG_LINUX_ICON_WINDOW 29017
	#define MSG_LINUX_FONT_NAME 29018
	#define MSG_LINUX_DRIVE_HIDE 29019
	#define MSG_LINUX_SOUND_VOLUME 29021
	// Environment, the Startup page: start at login, and the failure to change it
	#define MSG_LINUX_STARTUP 29022
	#define MSG_LINUX_AUTOSTART 29023
	#define MSG_LINUX_AUTOSTART_FAILED 29024
	// Environment, the Device List page: the places of the device list
	#define MSG_LINUX_DEVICE_LIST 29025
	#define MSG_LINUX_PLACES 29026
	#define MSG_LINUX_SHOW_MEDIA 29027
	#define MSG_LINUX_ICON_LABEL_ROWS 29028
	#define MSG_LINUX_FOLDER_ICONS 29029
	#define MSG_LINUX_ICON_SPACING 29030
	#define MSG_LINUX_DOPUS_FRAMES 29031  // Environment: an option of the frames DOpus draws
	#define MSG_LINUX_SHOW_HIDDEN 29032	  // Environment, Lister Display: files and folders with a dot
	#define MSG_LINUX_HIDDEN_OPACITY 29033	// Environment, Lister Display: beside Show hidden files and folders
	// Environment: the page of the fonts and frames of the desktop, and the
	// groups of the list of pages (config_environment_native.c)
	#define MSG_LINUX_FONTS_FRAMES 29034
	#define MSG_LINUX_GROUP_LISTER 29035
	#define MSG_LINUX_GROUP_APPEARANCE 29036
	#define MSG_LINUX_GROUP_ICONS 29037
	#define MSG_LINUX_GROUP_DEVICES 29038
	#define MSG_LINUX_GROUP_FILES 29039
	#define MSG_LINUX_GROUP_PROGRAMS 29040
	#define MSG_LINUX_GROUP_SESSION 29041
	#define MSG_LINUX_UPDATE_CHECK 29042  // Environment, the Startup page: the check for a new version
	#define MSG_LINUX_DELETE_TRASH 29043  // Environment, the Delete page: the Trash of the desktop
	#define MSG_LINUX_FOLDERS 29044		  // Environment, the Startup page: the program for directories
	#define MSG_LINUX_FOLDERS_FAILED 29045
	#define MSG_LINUX_TRASH_EXPIRE 29046	   // Environment, the Delete page: files leave the Trash at an age
	#define MSG_LINUX_TRASH_DAYS 29047		   // beside it: the age in days
	#define MSG_LINUX_DESKTOP_DIRECTORY 29048  // Environment, the Desktop page: Desktop Folder of the Amiga
	#define MSG_LINUX_PREVIEW 29049
	// Environment, Lister Display: the place of hidden files and folders in a list
	#define MSG_LINUX_HIDDEN_SORT 29050
	#define MSG_LINUX_HIDDEN_SORT_MIXED 29051
	#define MSG_LINUX_HIDDEN_SORT_FIRST 29052
	#define MSG_LINUX_HIDDEN_SORT_LAST 29053
	// Environment, the Desktop page: the view of a lister opened from a desktop icon
	#define MSG_LINUX_DESKTOP_VIEW 29054
	#define MSG_LINUX_DESKTOP_VIEW_NAME 29055
	#define MSG_LINUX_DESKTOP_VIEW_ICON 29056
	#define MSG_LINUX_DESKTOP_VIEW_ACTION 29057
	// Environment, Fonts and Frames: the look of the listers and the frames of the other windows
	#define MSG_LINUX_LOOK 29058
	#define MSG_LINUX_LOOK_AMIGA 29059
	#define MSG_LINUX_LOOK_MIXED 29060
	#define MSG_LINUX_LOOK_GTK 29061
#endif

#endif
