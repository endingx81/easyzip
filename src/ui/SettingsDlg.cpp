#include "SettingsDlg.h"
#include "AppSettings.h"
#include "FileAssociation.h"
#include "PathHelper.h"
#include "res/resource.h"
#include "UiTheme.h"
#include "../../../common/AiOpenUpdater.h"
#include <commctrl.h>
#include <uxtheme.h>

#pragma comment(lib, "uxtheme.lib")

namespace EasyZip
{
    static const int s_tab0Controls[] = {
        IDC_GRP_ASSOC,
        IDC_CHK_EXT_ZIP, IDC_CHK_EXT_7Z, IDC_CHK_EXT_RAR, IDC_CHK_EXT_ALZ, IDC_CHK_EXT_EGG,
        IDC_CHK_EXT_TAR, IDC_CHK_EXT_GZ, IDC_CHK_EXT_BZ2, IDC_CHK_EXT_XZ, IDC_CHK_EXT_ISO,
        IDC_CHK_EXT_CAB, IDC_CHK_EXT_TGZ, IDC_CHK_EXT_TBZ2, IDC_CHK_EXT_TXZ, IDC_CHK_EXT_001, IDC_CHK_EXT_EZC,
        IDC_LBL_WIN11_HINT,
        IDC_BTN_SELECT_ALL_ASSOC, IDC_BTN_CLEAR_ALL_ASSOC, IDC_BTN_CONNECT_SELECTED, IDC_BTN_WIN11_DEFAULT_APPS
    };

    // Apply the checked extensions as EasyZip defaults (UserChoice hash, so
    // Windows 11 accepts them immediately) and unregister the unchecked ones.
    // Returns the number of extensions that failed to connect.
    static int ApplySelectedAssociations(HWND hDlg, std::wstring& failedList)
    {
        struct AssocItem { int id; const wchar_t* ext; };
        static const AssocItem items[] = {
            { IDC_CHK_EXT_ZIP, L".zip" }, { IDC_CHK_EXT_7Z,  L".7z" },
            { IDC_CHK_EXT_RAR, L".rar" }, { IDC_CHK_EXT_ALZ, L".alz" },
            { IDC_CHK_EXT_EGG, L".egg" }, { IDC_CHK_EXT_TAR, L".tar" },
            { IDC_CHK_EXT_GZ,  L".gz" },  { IDC_CHK_EXT_BZ2, L".bz2" },
            { IDC_CHK_EXT_XZ,  L".xz" },  { IDC_CHK_EXT_ISO, L".iso" },
            { IDC_CHK_EXT_CAB, L".cab" }, { IDC_CHK_EXT_TGZ, L".tgz" },
            { IDC_CHK_EXT_TBZ2, L".tbz2" }, { IDC_CHK_EXT_TXZ, L".txz" },
            { IDC_CHK_EXT_001, L".001" }, { IDC_CHK_EXT_EZC, L".ezc" },
        };

        int failed = 0;
        failedList.clear();
        for (const auto& item : items)
        {
            if (IsDlgButtonChecked(hDlg, item.id) == BST_CHECKED)
            {
                if (!FileAssociation::SetDefaultForExtension(item.ext))
                {
                    failed++;
                    if (!failedList.empty()) failedList += L", ";
                    failedList += item.ext;
                }
            }
            else
            {
                FileAssociation::UnregisterExtension(item.ext);
            }
        }
        FileAssociation::RefreshShellIcons();
        return failed;
    }

    static const int s_tab1Controls[] = {
        IDC_GRP_SHELL,
        IDC_CHK_ENABLE_SHELL_MENU,
        IDC_LBL_SHELL_ITEMS,
        IDC_CHK_MENU_NEW_FOLDER,
        IDC_CHK_MENU_EXTRACT_SMART,
        IDC_CHK_MENU_EXTRACT_HERE,
        IDC_CHK_MENU_EXTRACT_FOLDER,
        IDC_CHK_MENU_COMPRESS,
        IDC_CHK_MENU_FAST_ZIP
    };

    static const int s_tab2Controls[] = {
        IDC_GRP_GENERAL,
        IDC_CHK_DEF_OPEN_FOLDER,
        IDC_CHK_AUTO_UPDATE,
        IDC_LBL_CURRENT_VERSION,
        IDC_BTN_CHECK_UPDATE
    };

    void SettingsDlg::Show(HWND hParent)
    {
        DialogBoxParamW(
            GetModuleHandleW(NULL),
            MAKEINTRESOURCEW(IDD_SETTINGS),
            hParent,
            DlgProc,
            0);
    }

    void SettingsDlg::SwitchTab(HWND hDlg, int tabIndex)
    {
        for (int id : s_tab0Controls)
        {
            ShowWindow(GetDlgItem(hDlg, id), (tabIndex == 0) ? SW_SHOW : SW_HIDE);
        }
        for (int id : s_tab1Controls)
        {
            ShowWindow(GetDlgItem(hDlg, id), (tabIndex == 1) ? SW_SHOW : SW_HIDE);
        }
        for (int id : s_tab2Controls)
        {
            ShowWindow(GetDlgItem(hDlg, id), (tabIndex == 2) ? SW_SHOW : SW_HIDE);
        }
        InvalidateRect(hDlg, NULL, TRUE);
    }

    INT_PTR CALLBACK SettingsDlg::DlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        switch (msg)
        {
        case WM_INITDIALOG:
        {
            // White background + blue primary button (clearMax v1.39 style).
            // Tab control itself stays native: its strip/page are already
            // light gray. EnableThemeDialogTexture makes themed checkboxes
            // draw the tab-page background instead of a gray rectangle;
            // the dialog erase below still paints the area outside the
            // tab white.
            EnableThemeDialogTexture(hDlg, ETDT_ENABLETAB);
            UiTheme::ApplyDialogTheme(hDlg, IDOK);

            HWND hTab = GetDlgItem(hDlg, IDC_TAB_SETTINGS);
            TCITEMW tie = { 0 };
            tie.mask = TCIF_TEXT;

            wchar_t tab1[] = L"파일 연결";
            tie.pszText = tab1;
            TabCtrl_InsertItem(hTab, 0, &tie);

            wchar_t tab2[] = L"셸 메뉴";
            tie.pszText = tab2;
            TabCtrl_InsertItem(hTab, 1, &tie);

            wchar_t tab3[] = L"일반 설정";
            tie.pszText = tab3;
            TabCtrl_InsertItem(hTab, 2, &tie);

            // Tab 0: File Associations
            CheckDlgButton(hDlg, IDC_CHK_EXT_ZIP, FileAssociation::IsExtensionRegistered(L".zip") ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_CHK_EXT_7Z,  FileAssociation::IsExtensionRegistered(L".7z")  ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_CHK_EXT_RAR, FileAssociation::IsExtensionRegistered(L".rar") ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_CHK_EXT_ALZ, FileAssociation::IsExtensionRegistered(L".alz") ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_CHK_EXT_EGG, FileAssociation::IsExtensionRegistered(L".egg") ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_CHK_EXT_TAR, FileAssociation::IsExtensionRegistered(L".tar") ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_CHK_EXT_GZ,  FileAssociation::IsExtensionRegistered(L".gz")  ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_CHK_EXT_BZ2, FileAssociation::IsExtensionRegistered(L".bz2") ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_CHK_EXT_XZ,  FileAssociation::IsExtensionRegistered(L".xz")  ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_CHK_EXT_ISO, FileAssociation::IsExtensionRegistered(L".iso") ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_CHK_EXT_CAB, FileAssociation::IsExtensionRegistered(L".cab") ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_CHK_EXT_TGZ, FileAssociation::IsExtensionRegistered(L".tgz") ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_CHK_EXT_TBZ2, FileAssociation::IsExtensionRegistered(L".tbz2") ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_CHK_EXT_TXZ, FileAssociation::IsExtensionRegistered(L".txz") ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_CHK_EXT_001, FileAssociation::IsExtensionRegistered(L".001") ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_CHK_EXT_EZC, FileAssociation::IsExtensionRegistered(L".ezc") ? BST_CHECKED : BST_UNCHECKED);

            // Tab 1: Shell Integration
            CheckDlgButton(hDlg, IDC_CHK_ENABLE_SHELL_MENU, AppSettings::Instance().GetEnableShellMenu() ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_CHK_MENU_NEW_FOLDER, AppSettings::Instance().GetMenuNewFolder() ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_CHK_MENU_EXTRACT_SMART, AppSettings::Instance().GetMenuExtractSmart() ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_CHK_MENU_EXTRACT_HERE, AppSettings::Instance().GetMenuExtractHere() ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_CHK_MENU_EXTRACT_FOLDER, AppSettings::Instance().GetMenuExtractFolder() ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_CHK_MENU_COMPRESS, AppSettings::Instance().GetMenuCompress() ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_CHK_MENU_FAST_ZIP, AppSettings::Instance().GetMenuFastZip() ? BST_CHECKED : BST_UNCHECKED);

            // Tab 2: General Options
            CheckDlgButton(hDlg, IDC_CHK_DEF_OPEN_FOLDER, AppSettings::Instance().GetOpenFolderAfterExtract() ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(hDlg, IDC_CHK_AUTO_UPDATE, AppSettings::Instance().GetAutoUpdate() ? BST_CHECKED : BST_UNCHECKED);
            std::wstring verText = L"현재 버전: v" + PathHelper::GetAppVersion();
            SetDlgItemTextW(hDlg, IDC_LBL_CURRENT_VERSION, verText.c_str());

            SwitchTab(hDlg, 0);
            return TRUE;
        }

        case WM_NOTIFY:
        {
            NMHDR* pnm = reinterpret_cast<NMHDR*>(lParam);
            if (pnm->idFrom == IDC_TAB_SETTINGS && pnm->code == TCN_SELCHANGE)
            {
                int curTab = TabCtrl_GetCurSel(pnm->hwndFrom);
                SwitchTab(hDlg, curTab);
                return TRUE;
            }
            break;
        }

        // Settings keeps the original theme-texture background handling:
        // EnableThemeDialogTexture (above) + transparent statics. Any
        // WM_ERASEBKGND/WM_CTLCOLOR* override here left COLOR_BTNFACE
        // rectangles behind the themed checkboxes (verified by capture).
        // The tab page/strip stay light gray; only the buttons change.
        case WM_CTLCOLORSTATIC:
        {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetBkMode(hdc, TRANSPARENT);
            return reinterpret_cast<INT_PTR>(GetStockObject(NULL_BRUSH));
        }

        case WM_DRAWITEM:
            return UiTheme::HandleDrawItem(lParam);

        case WM_COMMAND:
            switch (LOWORD(wParam))
            {
            case IDC_BTN_SELECT_ALL_ASSOC:
                CheckDlgButton(hDlg, IDC_CHK_EXT_ZIP, BST_CHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_7Z,  BST_CHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_RAR, BST_CHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_ALZ, BST_CHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_EGG, BST_CHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_TAR, BST_CHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_GZ,  BST_CHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_BZ2, BST_CHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_XZ,  BST_CHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_ISO, BST_CHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_CAB, BST_CHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_TGZ, BST_CHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_TBZ2, BST_CHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_TXZ, BST_CHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_001, BST_CHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_EZC, BST_CHECKED);
                return TRUE;

            case IDC_BTN_CLEAR_ALL_ASSOC:
                CheckDlgButton(hDlg, IDC_CHK_EXT_ZIP, BST_UNCHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_7Z,  BST_UNCHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_RAR, BST_UNCHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_ALZ, BST_UNCHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_EGG, BST_UNCHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_TAR, BST_UNCHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_GZ,  BST_UNCHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_BZ2, BST_UNCHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_XZ,  BST_UNCHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_ISO, BST_UNCHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_CAB, BST_UNCHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_TGZ, BST_UNCHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_TBZ2, BST_UNCHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_TXZ, BST_UNCHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_001, BST_UNCHECKED);
                CheckDlgButton(hDlg, IDC_CHK_EXT_EZC, BST_UNCHECKED);
                return TRUE;

            case IDC_BTN_CONNECT_SELECTED:
            {
                // Connect ONLY the checked extensions (UserChoice hash, so it
                // applies immediately on Windows 11, Bandizip-style).
                std::wstring failedList;
                int failed = ApplySelectedAssociations(hDlg, failedList);

                if (failed == 0)
                {
                    MessageBoxW(hDlg, L"선택한 파일 형식이 EasyZip으로 연결되었습니다.",
                                L"EasyZip", MB_OK | MB_ICONINFORMATION);
                }
                else
                {
                    std::wstring msg = L"일부 파일 형식을 연결하지 못했습니다: " + failedList +
                        L"\n\nWindows 기본 앱 설정에서 직접 지정해주세요.";
                    if (MessageBoxW(hDlg, msg.c_str(), L"EasyZip",
                                    MB_OKCANCEL | MB_ICONWARNING) == IDOK)
                    {
                        FileAssociation::OpenWindowsDefaultAppsSettings();
                    }
                }
                return TRUE;
            }

            case IDC_BTN_WIN11_DEFAULT_APPS:
            {
                // Fallback: open the Windows Default Apps settings page.
                FileAssociation::OpenWindowsDefaultAppsSettings();
                return TRUE;
            }

            case IDC_BTN_CHECK_UPDATE:
            {
                AiOpenUpdater::CheckAndUpdateAsync(hDlg, L"easyzip", L"EasyZip", PathHelper::GetAppVersion());
                return TRUE;
            }

            case IDOK:
            {
                // Save associations (checked = EasyZip default via UserChoice hash)
                std::wstring failedList;
                ApplySelectedAssociations(hDlg, failedList);

                // Save shell & general settings
                bool enableShell = (IsDlgButtonChecked(hDlg, IDC_CHK_ENABLE_SHELL_MENU) == BST_CHECKED);
                AppSettings::Instance().SetEnableShellMenu(enableShell);
                AppSettings::Instance().SetMenuNewFolder(IsDlgButtonChecked(hDlg, IDC_CHK_MENU_NEW_FOLDER) == BST_CHECKED);
                AppSettings::Instance().SetMenuExtractSmart(IsDlgButtonChecked(hDlg, IDC_CHK_MENU_EXTRACT_SMART) == BST_CHECKED);
                AppSettings::Instance().SetMenuExtractHere(IsDlgButtonChecked(hDlg, IDC_CHK_MENU_EXTRACT_HERE) == BST_CHECKED);
                AppSettings::Instance().SetMenuExtractFolder(IsDlgButtonChecked(hDlg, IDC_CHK_MENU_EXTRACT_FOLDER) == BST_CHECKED);
                AppSettings::Instance().SetMenuCompress(IsDlgButtonChecked(hDlg, IDC_CHK_MENU_COMPRESS) == BST_CHECKED);
                AppSettings::Instance().SetMenuFastZip(IsDlgButtonChecked(hDlg, IDC_CHK_MENU_FAST_ZIP) == BST_CHECKED);

                if (enableShell)
                {
                    FileAssociation::RegisterShellMenu();
                }
                else
                {
                    FileAssociation::UnregisterShellMenu();
                }

                AppSettings::Instance().SetOpenFolderAfterExtract(IsDlgButtonChecked(hDlg, IDC_CHK_DEF_OPEN_FOLDER) == BST_CHECKED);
                AppSettings::Instance().SetAutoUpdate(IsDlgButtonChecked(hDlg, IDC_CHK_AUTO_UPDATE) == BST_CHECKED);

                EndDialog(hDlg, IDOK);
                return TRUE;
            }

            case IDCANCEL:
                EndDialog(hDlg, IDCANCEL);
                return TRUE;
            }
            break;
        }

        return FALSE;
    }
}

