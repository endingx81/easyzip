#pragma once

#define IDC_STATIC                  -1

// Icons
#define IDI_APP_ICON                101

// Menus
#define IDR_MAIN_MENU               102
#define IDR_LIST_CONTEXT            103
#define IDR_TREE_CONTEXT            104

// Accelerators
#define IDA_ACCEL                   105

// Dialogs
#define IDD_PROGRESS                201
#define IDD_COMPRESS                202
#define IDD_SETTINGS                203
#define IDD_ABOUT                   204
#define IDD_PASSWORD                205

// Main Menu Commands
#define IDM_FILE_OPEN               1001
#define IDM_FILE_COMPRESS           1002
#define IDM_FILE_EXTRACT_ALL        1003
#define IDM_FILE_EXTRACT_SELECTED   1004
#define IDM_FILE_CLOSE              1005
#define IDM_FILE_EXIT               1006

#define IDM_EDIT_SELECT_ALL         1010
#define IDM_EDIT_INVERT_SELECT      1011
#define IDM_EDIT_DELETE             1012

#define IDM_VIEW_REFRESH            1020
#define IDM_VIEW_UP_FOLDER          1021
#define IDM_VIEW_COLLAPSE_ALL       1022
#define IDM_VIEW_EXPAND_ALL         1023

#define IDM_TOOLS_TEST              1030
#define IDM_TOOLS_SETTINGS          1031

#define IDM_CODEPAGE_AUTO           1050
#define IDM_CODEPAGE_CP949          1051
#define IDM_CODEPAGE_UTF8           1052
#define IDM_CODEPAGE_CP932          1053
#define IDM_CODEPAGE_CP936          1054
#define IDM_CODEPAGE_CP950          1055
#define IDM_CODEPAGE_CP1252         1056

#define IDM_HELP_ABOUT              1040
#define IDM_HELP_UPDATE             1041

// Toolbar Control IDs
#define IDC_TOOLBAR                 2001
#define IDC_STATUSBAR               2002
#define IDC_TREEVIEW                2003
#define IDC_LISTVIEW                2004
#define IDC_ADDRESS_BAR             2005
#define IDC_BTN_UP_FOLDER           2006
#define IDC_BTN_COLLAPSE_ALL        2007

// Progress Dialog Controls
#define IDC_PROG_BAR                3001
#define IDC_LBL_STATUS              3002
#define IDC_LBL_SPEED               3003
#define IDC_LBL_ETA                 3004
#define IDC_LBL_PROCESSED           3005
#define IDC_CHK_OPEN_FOLDER         3006
#define IDC_BTN_PAUSE               3007
#define IDC_BTN_CANCEL              3008

// Compress Dialog Controls
#define IDC_EDT_DEST_PATH           4001
#define IDC_BTN_BROWSE_DEST         4002
#define IDC_CMB_FORMAT              4003
#define IDC_CMB_LEVEL               4004
#define IDC_EDT_PASSWORD            4005
#define IDC_CHK_ENCRYPT_FILENAMES   4006
#define IDC_CMB_SPLIT_SIZE          4007
#define IDC_CMB_THREADS             4008
#define IDC_LBL_SOURCE_SUMMARY      4009

// Settings Dialog Controls
#define IDC_TAB_SETTINGS            5001
// Tab 0: File Association
#define IDC_GRP_ASSOC               5010
#define IDC_CHK_EXT_ZIP             5011
#define IDC_CHK_EXT_7Z              5012
#define IDC_CHK_EXT_RAR             5013
#define IDC_CHK_EXT_ALZ             5014
#define IDC_CHK_EXT_EGG             5015
#define IDC_CHK_EXT_TAR             5016
#define IDC_CHK_EXT_GZ              5017
#define IDC_CHK_EXT_BZ2             5018
#define IDC_CHK_EXT_XZ              5019
#define IDC_CHK_EXT_ISO             5020
#define IDC_BTN_SELECT_ALL_ASSOC    5021
#define IDC_BTN_CLEAR_ALL_ASSOC     5022
#define IDC_BTN_WIN11_DEFAULT_APPS  5023
#define IDC_LBL_WIN11_HINT          5024
#define IDC_BTN_CONNECT_SELECTED    5025
#define IDC_CHK_EXT_CAB             5026
#define IDC_CHK_EXT_TGZ             5027
#define IDC_CHK_EXT_TBZ2            5028
#define IDC_CHK_EXT_TXZ             5029
#define IDC_CHK_EXT_001             5045
#define IDC_CHK_EXT_EZC             5049
// Tab 1: Shell Integration
#define IDC_GRP_SHELL               5030
#define IDC_CHK_ENABLE_SHELL_MENU   5031
#define IDC_CHK_SHOW_SUBMENU        5032
#define IDC_CHK_MENU_EXTRACT_HERE   5033
#define IDC_CHK_MENU_EXTRACT_SMART  5034
#define IDC_CHK_MENU_EXTRACT_FOLDER 5035
#define IDC_CHK_MENU_EXTRACT_EACH   5036
#define IDC_CHK_MENU_FAST_ZIP       5037
#define IDC_CHK_MENU_COMPRESS       5038
#define IDC_CHK_MENU_NEW_FOLDER     5044
#define IDC_LBL_SHELL_ITEMS         5039
// Tab 2: General Settings
#define IDC_GRP_GENERAL             5040
#define IDC_CHK_DEF_OPEN_FOLDER     5041
#define IDC_CMB_DEF_FORMAT          5042
#define IDC_CMB_DEF_LEVEL           5043
#define IDC_CHK_AUTO_UPDATE         5046
#define IDC_BTN_CHECK_UPDATE        5047
#define IDC_LBL_CURRENT_VERSION     5048

// Password Prompt Dialog
#define IDC_EDT_INPUT_PASSWORD      6001
#define IDC_CHK_SHOW_PASSWORD       6002
#define IDC_LBL_PASSWORD_HINT       6003

