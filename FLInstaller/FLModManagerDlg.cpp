// FLModManagerDlg.cpp : implementation file
//
// Freelancer Mod Manager
// Copyright (C) 2003-2011 Matthew Lieder, Kevin 'Crazy' K�llner, Jason Hood
// 
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
// 
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
// 
// You should have received a copy of the GNU General Public License
// along with this program; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.

#include "stdafx.h"
#include "FLModManager.h"
#include "FLModManagerDlg.h"
#include "ProgressDlg.h"
#include "bini.h"
#include "ExtractWrapper.h"
#include "Shlwapi.h"
#include "IGRegistry.h"
#include "hyperlink.h"
#include "FolderDialog.h"
#include "ModOptionsDlg.h"
#include "ModInformationDlg.h"
#include "StringSet.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

CFLModManagerDlg *theDlg;

bool ErrorLoading = false;

static bool MigrateLegacyActivationState()
{
	HKEY legacyKey = NULL;
	LONG result = RegOpenKeyEx(HKEY_LOCAL_MACHINE,
		"Software\\Freelancer Mod Manager\\Activated", 0, KEY_READ, &legacyKey);
	if (result == ERROR_FILE_NOT_FOUND)
		return true;
	if (result != ERROR_SUCCESS)
		return false;

	HKEY userRoot = NULL;
	result = RegCreateKeyEx(HKEY_CURRENT_USER, "Software\\Freelancer Mod Manager",
		0, NULL, REG_OPTION_NON_VOLATILE, KEY_READ | KEY_WRITE, NULL, &userRoot, NULL);
	if (result != ERROR_SUCCESS)
	{
		RegCloseKey(legacyKey);
		return false;
	}

	HKEY userKey = NULL;
	result = RegOpenKeyEx(userRoot, "Activated", 0, KEY_READ, &userKey);
	if (result == ERROR_FILE_NOT_FOUND)
	{
		result = RegCreateKeyEx(userRoot, "Activated", 0, NULL, REG_OPTION_NON_VOLATILE,
			KEY_READ | KEY_WRITE, NULL, &userKey, NULL);
		if (result == ERROR_SUCCESS)
		{
			DWORD valueCount = 0;
			DWORD maxValueNameLength = 0;
			DWORD maxValueDataSize = 0;
			result = RegQueryInfoKey(legacyKey, NULL, NULL, NULL, NULL, NULL, NULL,
				&valueCount, &maxValueNameLength, &maxValueDataSize, NULL, NULL);
			std::vector<TCHAR> valueName(maxValueNameLength + 1);
			std::vector<BYTE> valueData(maxValueDataSize);
			BYTE emptyData = 0;
			for (DWORD i = 0; result == ERROR_SUCCESS && i < valueCount; ++i)
			{
				DWORD nameLength = maxValueNameLength + 1;
				DWORD dataLength = maxValueDataSize;
				DWORD type = 0;
				result = RegEnumValue(legacyKey, i, &valueName[0], &nameLength, NULL,
					&type, valueData.empty() ? &emptyData : &valueData[0], &dataLength);
				if (result == ERROR_SUCCESS)
				{
					result = RegSetValueEx(userKey, &valueName[0], 0, type,
						valueData.empty() ? &emptyData : &valueData[0], dataLength);
				}
			}
		}
	}

	if (userKey)
		RegCloseKey(userKey);
	RegCloseKey(userRoot);
	RegCloseKey(legacyKey);
	return result == ERROR_SUCCESS;
}

static void ReadBoolSetting(CIGRegistry& userReg, CIGRegistry& legacyReg,
	bool legacySettingsAvailable, CString name, bool* value)
{
	if (!userReg.ReadBool(name, value) && legacySettingsAvailable)
		legacyReg.ReadBool(name, value);
}

static void ReadStringSetting(CIGRegistry& userReg, CIGRegistry& legacyReg,
	bool legacySettingsAvailable, CString name, CString& value)
{
	if (!userReg.ReadString(name, value) && legacySettingsAvailable)
		legacyReg.ReadString(name, value);
}

class CMySplashWnd : public CSplashWnd
{
public:
//Constructors / Destructors
	CMySplashWnd();

	virtual BOOL Create();

	DECLARE_DYNCREATE(CMySplashWnd);
};

IMPLEMENT_DYNCREATE(CMySplashWnd, CSplashWnd);

CMySplashWnd::CMySplashWnd()
{
	SetBitmapToUse(IDB_SPLASH);
}

BOOL CMySplashWnd::Create()
{
	BOOL RetVal = CSplashWnd::Create();

	if (RetVal)
		SetWindowPos(&wndNoTopMost, 0, 0, 0, 0, SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);

	return RetVal;
}

// CAboutDlg dialog used for App About
class CAboutDlg : public CDialog
{
public:
	CAboutDlg();

// Dialog Data
	enum { IDD = IDD_ABOUTBOX };

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support

// Implementation
protected:
	DECLARE_MESSAGE_MAP()

public:
	virtual BOOL OnInitDialog();
	CHyperLink EmailLink;
	afx_msg void OnBnClickedPaypal();
};

CAboutDlg::CAboutDlg() : CDialog(CAboutDlg::IDD)
{

}

void CAboutDlg::DoDataExchange(CDataExchange* pDX)
{
	CDialog::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_EMAILME1, EmailLink);
}

BOOL CAboutDlg::OnInitDialog()
{
	CDialog::OnInitDialog();

	EmailLink.SetURL("mailto:flmmsupport@gmail.com?subject=FLMM donation");
	EmailLink.SetColours(EmailLink.GetLinkColour(),EmailLink.GetLinkColour(),EmailLink.GetHoverColour());

	return TRUE;  // return TRUE unless you set the focus to a control
	// EXCEPTION: OCX Property Pages should return FALSE
}

void CAboutDlg::OnBnClickedPaypal()
{
	ShellExecute(m_hWnd,"open","https://www.paypal.com/cgi-bin/webscr?cmd=_s-xclick&hosted_button_id=3510737","",theApp.AppDir,SW_RESTORE);
}

BEGIN_MESSAGE_MAP(CAboutDlg, CDialog)
	ON_BN_CLICKED(IDC_PAYPAL, OnBnClickedPaypal)
END_MESSAGE_MAP()


// CFLModManagerDlg dialog

CFLModManagerDlg::CFLModManagerDlg(CWnd* pParent /*=NULL*/)
	: CResizableDialog(CFLModManagerDlg::IDD, pParent)
	, UnzippedMod(-1)
	, ShowSplash(true)
	, CloseFLMM(true)
	, MakeFilesReadOnly(true)
	, MoveSGs(true)
	, bEnableSaveRestore(false)
	, bEnableModCaching(false)
	, bEnableLinking(false)
	, bAutoCheckforUpdates(true)
	, bUseNewListserver(true)
	, Initialized(false)
	, AutoInfo()
	, bModProcessingThreadActive(false)
	, Conflicts(NULL)
	, numConflicts(0)
	, LinkState(MF_ENABLED)
	, LogSeparated(true)
{
	m_hIcon = AfxGetApp()->LoadIcon(IDR_MAINFRAME);

	ImageList.Create(16,16,ILC_COLOR24 | ILC_MASK,25,5);
	ImageList.SetBkColor(CLR_NONE);
	ImageList.Add(theApp.LoadIcon(IDI_ENABLED));
	ImageList.Add(theApp.LoadIcon(IDI_DISABLED));

	SavedGameDirs.SetSize(3);
}

CFLModManagerDlg::~CFLModManagerDlg()
{
	CIGRegistry myReg(HKEY_CURRENT_USER, "Software");
	if (myReg.DownLevel("Freelancer Mod Manager", true))
	{
		myReg.WriteBool("ShowSplash",ShowSplash);
		myReg.WriteBool("CloseFLMM",CloseFLMM);
		myReg.WriteBool("MakeFilesReadOnly",MakeFilesReadOnly);
		myReg.WriteBool("MoveSavedGames",MoveSGs);
		myReg.WriteBool("EnableSaveRestore",bEnableSaveRestore);
		myReg.WriteBool("EnableModCaching",bEnableModCaching);
		myReg.WriteBool("EnableLinking",bEnableLinking);
		myReg.WriteBool("AutoCheckforUpdates",bAutoCheckforUpdates);
		myReg.WriteBool("UseNewListserver",bUseNewListserver);
		myReg.WriteString("FLDir",Directory);
		myReg.WriteString("User#2SGfolder",SavedGameDirs[1]);
		myReg.WriteString("User#3SGfolder",SavedGameDirs[2]);
		myReg.WriteDWORD("DMColor",DMColor);
		myReg.WriteDWORD("AMColor",AMColor);
		myReg.WriteDWORD("IMColor",IMColor);
		myReg.WriteDWORD("PMColor",PMColor);
	}

	for (int i=0;i<ModScript.GetCount();i++)
		delete ModScript[i];

	for (int i = 0; i < numConflicts; i++)
		delete[] Conflicts[i];
	delete[] Conflicts;
}

void CFLModManagerDlg::DoDataExchange(CDataExchange* pDX)
{
	CResizableDialog::DoDataExchange(pDX);
	DDX_Text(pDX, IDC_LOG, LogString);
	DDX_Control(pDX, IDC_MODLIST, ModListCtrl);
	DDX_Control(pDX, IDC_LOG, LogCtrl);
	DDX_Text(pDX, IDC_CONFLICTS, ConflictText);
	DDX_Control(pDX, IDC_DELETEMOD, DeleteBtn);
	DDX_Control(pDX, IDC_PROCESS, ProcessBtn);
	DDX_Control(pDX, IDOK, CloseBtn);
	DDX_Control(pDX, IDC_VIEWREADME, ReadmeBtn);
	DDX_Control(pDX, IDC_PROGRESS1, ProgressCtrl);
	DDX_Control(pDX, IDC_MODLINK, ModLinkBtn);
	DDX_Control(pDX, IDC_LAUNCHFL, LaunchFLBtn);
	DDX_Control(pDX, IDC_MODDOC, ModDocBtn);
	DDX_Control(pDX, IDC_FAQ, FAQBtn);
	DDX_Control(pDX, IDC_FLMMLINK, NewVersionBtn);
}

BEGIN_MESSAGE_MAP(CFLModManagerDlg, CResizableDialog)
	ON_WM_SYSCOMMAND()
	ON_WM_PAINT()
	ON_WM_QUERYDRAGICON()
	ON_WM_DROPFILES()
	ON_BN_CLICKED(IDOK, OnBnClickedOk)
	ON_BN_CLICKED(IDC_PROCESS, OnBnClickedProcess)
	ON_BN_CLICKED(IDC_VIEWREADME, OnBnClickedViewreadme)
	ON_BN_CLICKED(IDC_DELETEMOD, OnBnClickedDeletemod)
	ON_MESSAGE(WM_DEACTIVATEMOD, AutoDeactivateMod)
	ON_MESSAGE(WM_CONTINUEAUTOMATION, ContinueAutomation)
	ON_MESSAGE(WM_UPDATEDATA, UpdateDataMessage)
	ON_MESSAGE(_HYPERLINK_EVENT, OnHyperlinkClick)
	ON_MESSAGE(FLMM_PROCESSCMDLINE, ProcessCmdLine)
	ON_NOTIFY(LVN_ITEMCHANGED, IDC_MODLIST, OnLvnItemchangedModlist)
	ON_NOTIFY(LVN_ITEMACTIVATE, IDC_MODLIST, OnLvnItemActivateModlist)
	ON_NOTIFY(NM_CUSTOMDRAW, IDC_MODLIST, OnNMCustomdrawModlist)
	ON_NOTIFY(NM_RCLICK, IDC_MODLIST, OnNMRclickModlist)
	ON_COMMAND(ID_FILE_LAUNCHFREELANCER, OnFileLaunchfreelancer)
	ON_COMMAND(ID_FILE_LAUNCHFLSERVER, OnFileLaunchflserver)
	ON_COMMAND(ID_FILE_EXIT, OnFileExit)
	ON_COMMAND(ID_OPTIONS_SHOWSPLASHSCREEN, OnOptionsShowsplashscreen)
	ON_COMMAND(ID_OPTIONS_CLOSEFLMMWHENLAUNCHINGFREELANCERORFLSERVER, OnOptionsCloseflmm)
	ON_COMMAND(ID_OPTIONS_MAKEMODIFIEDFILESREADONLY, OnOptionsMakemodifiedfilesreadonly)
	ON_COMMAND(ID_OPTIONS_AUTOMATICALLYMOVESAVEDGAMES, OnOptionsAutomaticallymovesavedgames)
	ON_COMMAND(ID_OPTIONS_ENABLESAVERESTORE, OnOptionsEnablesaverestore)
	ON_COMMAND(ID_OPTIONS_ENABLEMODCACHING, OnOptionsEnablemodcaching)
	ON_COMMAND(ID_OPTIONS_ENABLELINKING, OnOptionsEnableLinking)
	ON_COMMAND(ID_OPTIONS_CHECKFORMODUPDATESONACTIVATING, OnOptionsCheckformodupdatesonactivating)
	ON_COMMAND(ID_OPTIONS_USENEWLISTSERVER, OnOptionsUsenewlistserver)
	ON_COMMAND(ID_OPTIONS_CHOOSEADIFFERENTFREELANCERDIRECTORY, OnOptionsChooseadifferentfreelancerdirectory)
	ON_COMMAND(ID_CHANGECOLORS_DEACTIVATEDMOD, OnChangecolorsDeactivatedmod)
	ON_COMMAND(ID_CHANGECOLORS_ACTIVATEDMOD, OnChangecolorsActivatedmod)
	ON_COMMAND(ID_CHANGECOLORS_POSSIBLYINCOMPATIBLEMOD, OnChangecolorsPossiblyincompatiblemod)
	ON_COMMAND(ID_CHANGECOLORS_INCOMPATIBLEMOD, OnChangecolorsIncompatiblemod)
	ON_COMMAND(ID_USER2FOLDER, OnUser2folder)
	ON_COMMAND(ID_USER3FOLDER, OnUser3folder)
	ON_COMMAND(ID_TOOLS_OPENMODSFOLDER, OnToolsOpenmodsfolder)
	ON_COMMAND(ID_TOOLS_OPENSAVEDGAMEFOLDER, OnToolsOpensavedgamefolder)
	ON_COMMAND(ID_TOOLS_CREATEVERSIONXML, OnToolsCreateVersionXML)
	ON_COMMAND(ID_TOOLS_RELOADMODS, OnToolsReloadmods)
	ON_COMMAND(ID_TOOLS_RESTOREBACKUPS, OnToolsRestorebackups)
	ON_COMMAND(ID_TOOLS_CLEARMODCACHE, OnToolsClearmodcache)
	ON_COMMAND(ID_TOOLS_ERASELOG, OnToolsEraselog)
	ON_COMMAND(ID_TOOLS_DELETEAUTOSAVE, OnToolsDeleteautosave)
	ON_COMMAND(ID_HELP_README, OnHelpReadme)
	ON_COMMAND(ID_HELP_VIEWF, OnHelpViewf)
	ON_COMMAND(ID_HELP_HOWDOIMAKEAMODWORKWITHFLMM, OnHelpHowdoimakeamodworkwithflmm)
	ON_COMMAND(ID_HELP_CHECKFORNEWVERSION, OnHelpCheckfornewversion)
	ON_COMMAND(ID_HELP_ABOUT, OnHelpAbout)
	ON_COMMAND(ID_MM_SHOWMODFOLDER, OnModMenuShowFolder)
	ON_COMMAND(ID_MM_VIEWMODSTATS, OnModMenuViewStats)
	ON_COMMAND(ID_MM_CLEARMODSCACHE, OnModMenuClearModsCache)
	ON_COMMAND(ID_MM_MODUPDATE, OnModMenuModUpdate)
	ON_COMMAND(ID_MM_MODRELOAD, OnModMenuModReload)
	ON_COMMAND(ID_MM_MODANALYZE, OnModMenuModAnalyze)
END_MESSAGE_MAP()


BOOL CFLModManagerDlg::OnInitDialog()
{
	CResizableDialog::OnInitDialog();

	// Load accelerator keys...
	m_hAccel = ::LoadAccelerators(AfxGetInstanceHandle(),MAKEINTRESOURCE(IDR_ACCELERATOR1));
	ASSERT(m_hAccel);

	// Set the icon for this dialog.  The framework does this automatically
	//  when the application's main window is not a dialog
	SetIcon(m_hIcon, TRUE);			// Set big icon
	SetIcon(m_hIcon, FALSE);		// Set small icon

	ModListCtrl.SetImageList(&ImageList,LVSIL_SMALL);
	ModListCtrl.DragAcceptFiles();

	//CButtonST initialization
	ProcessBtn.SetIcon(IDI_OK,NULL);
	CloseBtn.SetIcon(IDI_NO,NULL);
	ReadmeBtn.SetIcon(IDI_TEXT,NULL);
	DeleteBtn.SetIcon(IDI_TRASH,NULL);

	LaunchFLBtn.SetColours(LaunchFLBtn.GetLinkColour(),LaunchFLBtn.GetLinkColour(),LaunchFLBtn.GetHoverColour());
	ModDocBtn.SetColours(ModDocBtn.GetLinkColour(),ModDocBtn.GetLinkColour(),ModDocBtn.GetHoverColour());
	FAQBtn.SetColours(FAQBtn.GetLinkColour(),FAQBtn.GetLinkColour(),FAQBtn.GetHoverColour());
	NewVersionBtn.SetColours(NewVersionBtn.GetLinkColour(),NewVersionBtn.GetLinkColour(),NewVersionBtn.GetHoverColour());
	ModLinkBtn.SetColours(ModLinkBtn.GetLinkColour(),ModLinkBtn.GetLinkColour(),ModLinkBtn.GetHoverColour());

	AddAnchor(IDC_PROCESS,MIDDLE_RIGHT);
	AddAnchor(IDOK,MIDDLE_RIGHT);
	AddAnchor(IDC_CONFLICTS,MIDDLE_LEFT,MIDDLE_RIGHT);
	AddAnchor(IDC_PROGRESS1,MIDDLE_LEFT,MIDDLE_RIGHT);
	AddAnchor(IDC_DELETEMOD,TOP_RIGHT);
	AddAnchor(IDC_MODLIST,TOP_LEFT,MIDDLE_RIGHT);
	AddAnchor(IDC_LOGLABEL,MIDDLE_LEFT);
	AddAnchor(IDC_LOG,MIDDLE_LEFT,BOTTOM_RIGHT);
	AddAnchor(IDC_LAUNCHFL,BOTTOM_LEFT);
	AddAnchor(IDC_MODDOC,CSize(33,100));
	AddAnchor(IDC_FAQ,CSize(66,100));
	AddAnchor(IDC_FLMMLINK,BOTTOM_RIGHT);
	AddAnchor(IDC_GROUPBOX1,TOP_LEFT,MIDDLE_LEFT);
	AddAnchor(IDC_DESCRIPTION,TOP_LEFT,MIDDLE_LEFT);
	AddAnchor(IDC_VIEWREADME,MIDDLE_LEFT);

	CIGRegistry userReg(HKEY_CURRENT_USER, "Software");
	CIGRegistry legacyReg(HKEY_LOCAL_MACHINE, "Software", false);
	bool userSettingsAvailable = userReg.DownLevel("Freelancer Mod Manager", true);
	bool legacySettingsAvailable = legacyReg.DownLevel("Freelancer Mod Manager");
	if (!userSettingsAvailable)
	{
		AfxMessageBox("Unable to access/create 'HKCU\\Software\\Freelancer Mod Manager'.",NULL, MB_ICONERROR);
		EndDialog(1);
		return TRUE;
	}

	ReadBoolSetting(userReg, legacyReg, legacySettingsAvailable, "ShowSplash", &ShowSplash);
	ReadBoolSetting(userReg, legacyReg, legacySettingsAvailable, "CloseFLMM", &CloseFLMM);
	ReadBoolSetting(userReg, legacyReg, legacySettingsAvailable, "MakeFilesReadOnly", &MakeFilesReadOnly);
	ReadBoolSetting(userReg, legacyReg, legacySettingsAvailable, "MoveSavedGames", &MoveSGs);
	ReadBoolSetting(userReg, legacyReg, legacySettingsAvailable, "EnableSaveRestore", &bEnableSaveRestore);
	ReadBoolSetting(userReg, legacyReg, legacySettingsAvailable, "EnableModCaching", &bEnableModCaching);
	ReadBoolSetting(userReg, legacyReg, legacySettingsAvailable, "EnableLinking", &bEnableLinking);
	ReadBoolSetting(userReg, legacyReg, legacySettingsAvailable, "AutoCheckforUpdates", &bAutoCheckforUpdates);
	ReadBoolSetting(userReg, legacyReg, legacySettingsAvailable, "UseNewListserver", &bUseNewListserver);
	ReadStringSetting(userReg, legacyReg, legacySettingsAvailable, "FLDir", Directory);
	ReadStringSetting(userReg, legacyReg, legacySettingsAvailable, "User#2SGfolder", SavedGameDirs[1]);
	ReadStringSetting(userReg, legacyReg, legacySettingsAvailable, "User#3SGfolder", SavedGameDirs[2]);
	if (!userReg.ReadDWORD("DMColor",&DMColor) &&
		(!legacySettingsAvailable || !legacyReg.ReadDWORD("DMColor",&DMColor)))
		DMColor = RGB(0,0,0);
	if (!userReg.ReadDWORD("AMColor",&AMColor) &&
		(!legacySettingsAvailable || !legacyReg.ReadDWORD("AMColor",&AMColor)))
		AMColor = RGB(0,128,64);
	if (!userReg.ReadDWORD("IMColor",&IMColor) &&
		(!legacySettingsAvailable || !legacyReg.ReadDWORD("IMColor",&IMColor)))
		IMColor = RGB(255,0,0);
	if (!userReg.ReadDWORD("PMColor",&PMColor) &&
		(!legacySettingsAvailable || !legacyReg.ReadDWORD("PMColor",&PMColor)))
		PMColor = RGB(255,128,0);

	if (Directory.IsEmpty())
	{
		CIGRegistry gameReg(HKEY_LOCAL_MACHINE, "Software", false);
		if (gameReg.DownLevel("Microsoft\\Microsoft Games"))
		{
			if (gameReg.DownLevel("Freelancer\\1.0") || gameReg.DownLevel("Freelancer Trial\\1.0"))
			{
				gameReg.ReadString("AppPath",Directory);
			}
		}
	}

	if (!MigrateLegacyActivationState())
		AfxMessageBox("Could not migrate the previous activated-mod registry data. "
			"Some mod activation states may need to be restored manually.", NULL, MB_ICONWARNING);

	if (!ValidateFLDir(true))
	{
		EndDialog(1);
		return TRUE;
	}

	if (bEnableSaveRestore)
		EnableSaveRestore("Freelancer Mod Manager",TRUE);

	UpdateMenuChecks();

	char* tmpchar = _strdup(theApp.m_lpCmdLine);
	if (ProcessCmdLine((WPARAM)tmpchar) != 0)
	{
		EndDialog(1);
		return TRUE;
	}

	//use new listserver if chosen
	if (bUseNewListserver)
	{
		ReplaceListserver();
	}

	Initialized = true;
	return FALSE;  // return TRUE unless you set the focus to a control
}

void CFLModManagerDlg::OnSysCommand(UINT nID, LPARAM lParam)
{
	CResizableDialog::OnSysCommand(nID, lParam);
}

// If you add a minimize button to your dialog, you will need the code below
//  to draw the icon.  For MFC applications using the document/view model,
//  this is automatically done for you by the framework.

void CFLModManagerDlg::OnPaint() 
{
	if (IsIconic())
	{
		CPaintDC dc(this); // device context for painting

		SendMessage(WM_ICONERASEBKGND, reinterpret_cast<WPARAM>(dc.GetSafeHdc()), 0);

		// Center icon in client rectangle
		int cxIcon = GetSystemMetrics(SM_CXICON);
		int cyIcon = GetSystemMetrics(SM_CYICON);
		CRect rect;
		GetClientRect(&rect);
		int x = (rect.Width() - cxIcon + 1) / 2;
		int y = (rect.Height() - cyIcon + 1) / 2;

		// Draw the icon
		dc.DrawIcon(x, y, m_hIcon);
	}
	else
	{
		CResizableDialog::OnPaint();
	}
}

// The system calls this function to obtain the cursor to display while the user drags
//  the minimized window.
HCURSOR CFLModManagerDlg::OnQueryDragIcon()
{
	return static_cast<HCURSOR>(m_hIcon);
}

bool CFLModManagerDlg::Log(CString text)
{
	LogString = text + "\r\n" + LogString;
	LogSeparated = false;

	SendMessage(WM_UPDATEDATA);

	return false;
}

bool CFLModManagerDlg::Logf(CString format, ...)
{
	CString buf;
	va_list args;
	va_start(args, format);
	buf.FormatV(format, args);
	va_end(args);
	return Log(buf);
}

bool CFLModManagerDlg::LogSeparate()
{
	if (!LogSeparated)
	{
		Log("--------------------");
		LogSeparated = true;
	}
	return false;
}

bool CFLModManagerDlg::ClearLog()
{
	LogString.Empty();
	LogSeparated = true;

	SendMessage(WM_UPDATEDATA);
	return true;
}


afx_msg LRESULT CFLModManagerDlg::UpdateDataMessage(WPARAM, LPARAM)
{
	UpdateData(FALSE);
	return 0;
}

void CFLModManagerDlg::OnBnClickedOk()
{
	OnOK();
}


afx_msg LRESULT CFLModManagerDlg::AutoDeactivateMod(WPARAM wParam, LPARAM lParam)
{
	ShowWindow(TRUE);
	
	if (AutoInfo.state == AUTOFLMM_WAITING)
		ContinueAutomation(AUTOFLMM_DEACTIVATING);

	return 0;
}

bool Waiting = false;
UINT FLExit( LPVOID pParam )
{
	HANDLE handle = (HANDLE)pParam;

	Waiting = true;

	if (WaitForSingleObject(handle,INFINITE) == WAIT_OBJECT_0)
		theDlg->PostMessage(WM_DEACTIVATEMOD);
	CloseHandle(handle);

	Waiting = false;

	return 0;
}

void CFLModManagerDlg::UpdateThreadingState(bool bStart)
{
	ProcessBtn.ShowWindow(!bStart);
	CloseBtn.EnableWindow(!bStart);
	DeleteBtn.EnableWindow(!bStart);

	UINT state = bStart ? MF_GRAYED : MF_ENABLED;
	CMenu *pMenu = GetMenu();
	pMenu->EnableMenuItem(ID_FILE_LAUNCHFREELANCER, state);
	pMenu->EnableMenuItem(ID_FILE_LAUNCHFLSERVER, state);
	pMenu->EnableMenuItem(ID_FILE_EXIT, state);
	pMenu->EnableMenuItem(ID_OPTIONS_MAKEMODIFIEDFILESREADONLY, state);
	pMenu->EnableMenuItem(ID_OPTIONS_AUTOMATICALLYMOVESAVEDGAMES, state);
	pMenu->EnableMenuItem(ID_OPTIONS_ENABLEMODCACHING, state);
	pMenu->EnableMenuItem(ID_OPTIONS_ENABLELINKING, bStart ? MF_GRAYED : LinkState);
	pMenu->EnableMenuItem(ID_OPTIONS_CHOOSEADIFFERENTFREELANCERDIRECTORY, state);
	pMenu->EnableMenuItem(ID_USER2FOLDER, state);
	pMenu->EnableMenuItem(ID_USER3FOLDER, state);
	pMenu->EnableMenuItem(ID_TOOLS_RESTOREBACKUPS, state);
	pMenu->EnableMenuItem(ID_TOOLS_CLEARMODCACHE, state);
	pMenu->EnableMenuItem(ID_TOOLS_DELETEAUTOSAVE, state);
}

UINT CFLModManagerDlg::ModProcessingThread( LPVOID pParam )
{
	CFLModManagerDlg *pDlg = (CFLModManagerDlg*)pParam;

	int CurSel = pDlg->ModListCtrl.GetNextItem(-1,LVNI_SELECTED);
	if (CurSel < 0)
	{
		pDlg->bModProcessingThreadActive = false;
		return 0;
	}

	CString LastCombinedName = pDlg->CombineModNames();
	bool RestoreBackups = false;
	bool Error = false;

	if (pDlg->ModScript[CurSel]->Activated)
	{
		CStringArray activeNames;
		CIGRegistry myReg(HKEY_CURRENT_USER,"Software",false);
		if (!myReg.DownLevel("Freelancer Mod Manager\\Activated") || !myReg.ReadStringArray("Order", activeNames))
		{
			AfxMessageBox("Could not find list of activated mods!\nHKCU\\Software\\Freelancer Mod Manager\\Activated\\Order", MB_ICONEXCLAMATION);
			pDlg->bModProcessingThreadActive = false;
			return 0;
		}
		int index = 0;
		if (!CModScript::FileSearch(pDlg->ModScript[CurSel]->ScriptDirTitle, activeNames, index))
		{
			AfxMessageBox("Could not find '" + pDlg->ModScript[CurSel]->ScriptDirTitle + "' in list of activated mods!\nHKCU\\Software\\Freelancer Mod Manager\\Activated\\Order", MB_ICONEXCLAMATION);
			pDlg->bModProcessingThreadActive = false;
			return 0;
		}

		CArray<int,int> ModsToDeactivate;
		ModsToDeactivate.Add(CurSel);
		for (int i = index; ++i < activeNames.GetCount();)
		{
			for (int j = 0; j < pDlg->ModScript.GetCount(); j++)
			{
				if (pDlg->ModScript[j]->ScriptDirTitle.CompareNoCase(activeNames[i]) == 0)
				{
					ModsToDeactivate.Add(~j);
					break;
				}
			}
		}

		int Range = 0;

		for (int i = 0; i < ModsToDeactivate.GetCount(); i++)
		{
			int modIndex = ModsToDeactivate[i];
			if (modIndex < 0)
			{
				ModsToDeactivate.RemoveAt(i--);
				continue;
			}

			Range += CountFileLines(pDlg->ModScript[modIndex]->BackupDir + "\\File.lst");

			for (int k = i + 1; k < ModsToDeactivate.GetCount(); k++)
			{
				int j = ModsToDeactivate[k];
				if (j >= 0)
					continue;

				j = ~j;
				if ((pDlg->Conflicts[modIndex][j] == 0 && (pDlg->ModScript[modIndex]->Header.SaveSafe || !pDlg->ModScript[j]->bModifiesRestart)))
					continue;

				ModsToDeactivate[k] = j;
			}
		}

		if (ModsToDeactivate.GetCount() > 1 && pDlg->AutoInfo.state != AUTOFLMM_DEACTIVATING)
		{
			CString Msg = "Because other mods modify the same files, the following mods will also be deactivated:\n\n";
			for (int i = ModsToDeactivate.GetCount(); --i > 0;)
			{
				Msg += pDlg->ModScript[i]->Header.Name;
				Msg += "\n";
			}
			Msg += "\nContinue deactivation?";
			if (AfxMessageBox(Msg, MB_YESNO | MB_ICONQUESTION) == IDNO)
			{
				pDlg->bModProcessingThreadActive = false;
				return 0;
			}
		}

		pDlg->UpdateThreadingState(true);

		pDlg->ProgressCtrl.ShowWindow(TRUE);
		pDlg->ProgressCtrl.SetPos(0);
		pDlg->ProgressCtrl.SetRange(0,Range*2);
		pDlg->ProgressCtrl.SetStep(1);

		for (int i = ModsToDeactivate.GetCount(); --i >= 0;)
		{
			CModScript* CurMod = pDlg->ModScript[ModsToDeactivate[i]];

			if (!CurMod->Deactivate(true))
			{
				CString msg = "Error: FLMM has determined that '" + CurMod->Header.Name + "' won't properly deactivate.";
				pDlg->Log(msg);
				AfxMessageBox(msg + "\n\nThis was only the test run, so no files were changed.\nLook in the log for more details.", MB_ICONEXCLAMATION);
				Error = true;
			}
			else if (!CurMod->Deactivate(false))
			{
				CString msg = "Error: problem deactivating '" + CurMod->Header.Name + "'.";
				pDlg->Log(msg);
				if (AfxMessageBox(msg + "\nLook in the log for more details.\n\n Do you wish to restore backups (strongly recommended)?", MB_YESNO | MB_ICONEXCLAMATION) == IDYES)
				{
					RestoreBackups = true;
				}
				Error = true;
				break;
			}
			else
			{
				SHDeleteFile(CurMod->BackupDir, true);
				RemoveDirectory(pDlg->Directory + "flmmbak");
				pDlg->Log("Deactivation of '" + CurMod->Header.Name + "' successful.");
			}
		}

		if (pDlg->MoveSGs && (LastCombinedName != pDlg->CombineModNames()))
		{
			pDlg->MoveSavedGames("",LastCombinedName);
			pDlg->MoveSavedGames(pDlg->CombineModNames(),"");
		}
	}
	else
	{
		CModScript* CurMod = pDlg->ModScript[CurSel];

		pDlg->UpdateThreadingState(true);

		pDlg->ProgressCtrl.ShowWindow(TRUE);
		pDlg->ProgressCtrl.SetPos(0);
		pDlg->ProgressCtrl.SetStep(1);

		if (CModScript::Analyze)
		{
			pDlg->ProgressCtrl.SetRange(0,CurMod->Data.GetCount());
			CurMod->Activate(true);
			Error = true;
		}
		else
		{
			pDlg->ProgressCtrl.SetRange(0,CurMod->Data.GetCount()*2);

			if (pDlg->MoveSGs && !CurMod->Header.SaveSafe)
				pDlg->MoveSavedGames("", LastCombinedName);

			if (!CurMod->Activate(true))
			{
				CString msg = "Error: FLMM has determined that '" + CurMod->Header.Name + "' won't properly activate.";
				pDlg->Log(msg);
				AfxMessageBox(msg + "\n\nThis was only the test run, so no files were changed.\nLook in the log for more details.", MB_ICONEXCLAMATION);
				Error = true;
			}
			else if (!CurMod->Activate())
			{
				CString msg = "Error: problem activating '" + CurMod->Header.Name + "'.";
				pDlg->Log(msg);
				AfxMessageBox(msg + "\n\nLook in the log for more details.", MB_ICONEXCLAMATION);
				Error = true;
			}
			else if (CModScript::RestoreFiles.IsEmpty())
			{
				pDlg->Log("Activating '" + CurMod->Header.Name + "' with these options does nothing.");
			}
			else
			{
				pDlg->Log("Activation of '" + CurMod->Header.Name + "' successful.");
			}

			if (pDlg->MoveSGs && !CurMod->Header.SaveSafe)
			{
				if (Error)
					pDlg->MoveSavedGames(LastCombinedName, "");
				else
					pDlg->MoveSavedGames(pDlg->CombineModNames(), "");
			}
		}

		if (Error)
		{
			while (!CModScript::RestoreFiles.IsEmpty())
			{
				CString fnew = CModScript::RestoreFiles.RemoveHead();
				CString fold = CModScript::RestoreFiles.RemoveHead();
				SHDeleteFile(fnew);
				if (!fold.IsEmpty())
					SHRenameFile(fold, fnew);
			}
			SHDeleteFile(CurMod->BackupDir, true);
			RemoveDirectory(pDlg->Directory + "flmmbak");
		}
		else
		{
			CStringArray FileList;
			while (!CModScript::RestoreFiles.IsEmpty())
			{
				CString fnew = CModScript::RestoreFiles.RemoveHead();
				CString fold = CModScript::RestoreFiles.RemoveHead();
				if (fnew.Left(pDlg->Directory.GetLength()) == pDlg->Directory)
				{
					if (fold.IsEmpty())
					{
						fold = '+';
						fold += fnew.Mid(pDlg->Directory.GetLength());
					}
					else if (fold.Mid(pDlg->Directory.GetLength(), 7) == "flmmbak")
					{
						fold = ' ';
						fold += fnew.Mid(pDlg->Directory.GetLength());
					}
					else
					{
						CString tmp;
						tmp = ' ';
						tmp += fnew.Mid(pDlg->Directory.GetLength());
						tmp += '\t';
						tmp += fold.Mid(pDlg->Directory.GetLength());
						fold = tmp;
					}
				}
				else
				{
					fold = (fold.IsEmpty()) ? '#' : '*';
					fold += fnew.Mid(pDlg->GetSavedGameDir().GetLength()+1);
				}
				FileList.Add(fold);
			}
			if (!FileList.IsEmpty())
			{
				CString filelst = CurMod->BackupDir + "\\File.lst";
				CreateNewDirectories(filelst, false);
				CModScript::WriteFile(filelst, FileList);
			}
		}
	}

	pDlg->bModProcessingThreadActive = false;
	if (!CModScript::Analyze)
		pDlg->RefreshModList();
	pDlg->ProgressCtrl.ShowWindow(FALSE);
	pDlg->UpdateThreadingState(false);

	if (RestoreBackups)
		pDlg->OnToolsRestorebackups();

	if (CModScript::Analyze)
	{
		CModScript::Analyze = false;
		pDlg->LogSeparate();
	}
	else
		pDlg->PostMessage(WM_CONTINUEAUTOMATION, Error ? AUTOFLMM_ERROR : AUTOFLMM_CONTINUE);

	return 0;
}

void CFLModManagerDlg::OnBnClickedProcess()
{
	if (bModProcessingThreadActive)
	{
		AutoInfo.Clear();
		return;
	}

	if (AutoInfo.state == AUTOFLMM_WAITING)
		AutoInfo.Clear();

	int CurSel = ModListCtrl.GetNextItem(-1,LVNI_SELECTED);
	if (CurSel < 0)
	{
		AutoInfo.Clear();
		return;
	}

	if (CModScript::Analyze)
	{
		LogSeparate();
		Log("Analyzing '" + ModScript[CurSel]->Header.Name + "'...");
	}
	else
	{
		if (theApp.IsFreelancerRunning())
		{
			MessageBox("Please close Freelancer before activating/deactivating mods.");
			AutoInfo.Clear();
			return;
		}
		if (theApp.IsFLServerRunning())
		{
			CString msg = "Are you sure you want to ";
			msg += ModScript[CurSel]->Activated ? "deactivate" : "activate";
			msg += " a mod while FLServer is running?";
			if (MessageBox(msg, NULL, MB_YESNO | MB_ICONQUESTION) == IDNO)
			{
				AutoInfo.Clear();
				return;
			}
		}
	}

	CModScript* SelMod = ModScript[CurSel];

	if (!SelMod->Activated)
	{
		//Check for mod update
		if (!CModScript::Analyze && bAutoCheckforUpdates && !SelMod->Header.ModUpdateURL.IsEmpty())
		{
			if (ModUpdater.UpdateMod(CurSel, true) == 1)
			{
				LoadMod(CurSel);
				if (ErrorLoading)
				{
					MessageBox("There was a problem while reloading the mod. Please read the log for more information.");
					ErrorLoading = false;
				}
				SelMod = ModScript[CurSel];
			}
		}

		if (!SelMod->ModOption.IsEmpty())
		{
			// if automatically activating a mod, use any specified mod options instead
			bool skipOptionDlg = false;
			if (AutoInfo.state == AUTOFLMM_ACTIVATING)
			{
				for (int i=0;i<AutoInfo.GetModCount();i++)
				{
					if (AutoInfo.GetMod(i).index == CurSel)
					{
						if (!AutoInfo.GetMod(i).options.empty())
						{
							for (int j=0;j<(int)AutoInfo.GetMod(i).options.size();j++)
							{
								int k = SelMod->FindModOption(AutoInfo.GetMod(i).options[j].OptionId);
								SelMod->ModOption[k].selectedItem = AutoInfo.GetMod(i).options[j].ItemId;
							}

							skipOptionDlg = true;
						}
						break;
					}
				}
			}

			if (!skipOptionDlg)
			{
				CModOptionsDlg MODlg(NULL,SelMod);
				if (MODlg.DoModal() == IDCANCEL)
				{
					ProgressCtrl.ShowWindow(FALSE);
					ProcessBtn.ShowWindow(TRUE);
					ProcessBtn.RedrawWindow();
					AutoInfo.Clear();
					return;
				}
				Invalidate();
				RedrawWindow();
			}

			SelMod->CheckForSkips();
			if (!CModScript::Analyze)
				CheckConflicts();
		}

		// if the mod modifies an existing Restart.fl file, make sure it exists
		for (int i=0;i<SelMod->Data.GetCount();i++)
		{
			if (!SelMod->Data[i].Skip && SelMod->Data[i].subType == MSData::SubType::Restart)
			{
				if (SelMod->Data[i].MethodType != COPYFILE && !SelMod->Data[i].newFile && !PathFileExists(SelMod->Data[i].FileToModify))
				{
					if (CModScript::Analyze)
						Log("Error: An existing Restart.fl file is required.");
					else
						MessageBox("This mod requires an existing Restart.fl file. Please run Freelancer first before trying to activate this mod again.", NULL, MB_ICONINFORMATION);

					AutoInfo.Clear();
					return;
				}
				break;
			}
		}

		if (!CModScript::Analyze)
		{
			if (!SelMod->Header.SaveSafe)
			{
				for (int i=0;i<ModScript.GetCount();i++)
				{
					if (ModScript[i]->Activated && ModScript[i]->bModifiesRestart)
					{
						MessageBox("Please deactivate '" + ModScript[i]->Header.Name + "' before activating any non-savesafe mods.", NULL, MB_ICONINFORMATION);
						AutoInfo.Clear();
						return;
					}
				}
			}

			CString ConflictText2, PossibleText, ExclusiveText;
			for (int i=0;i<ModScript.GetCount();i++)
			{
				if (Conflicts[i][CurSel] == 1)
				{
					if (PossibleText.IsEmpty())
						PossibleText = "Because certain other mods modify the same files (namely ";
					PossibleText += ModScript[i]->Header.Name + ", ";
				}
				else if (Conflicts[i][CurSel] == 2)
				{
					if (SelMod->Header.Exclusive)
					{
						if (ExclusiveText.IsEmpty())
							ExclusiveText = "This mod is exclusive, meaning that no other mods can be active. Please deactivate ";
						ExclusiveText += ModScript[i]->Header.Name + ", ";
					}
					else if (ModScript[i]->Header.Exclusive)
					{
						if (ExclusiveText.IsEmpty())
							ExclusiveText = "Please deactivate the exclusive mod '" + ModScript[i]->Header.Name + "'";
					}
					else
					{
						if (ConflictText2.IsEmpty())
							ConflictText2 = "FLMM has determined that this mod conflicts with the following mods: ";
						ConflictText2 += ModScript[i]->Header.Name + ", ";
					}
				}
			}
			if (!ExclusiveText.IsEmpty())
			{
				if (ExclusiveText.Right(2) == ", ")
					ExclusiveText.Truncate(ExclusiveText.GetLength()-2);
				ExclusiveText += " before trying to activate this mod.";
				MessageBox(ExclusiveText,NULL,MB_ICONERROR);
				AutoInfo.Clear();
				return;
			}
			else if (!ConflictText2.IsEmpty())
			{
				ConflictText2.Truncate(ConflictText2.GetLength()-2);
				ConflictText2 += "\nThere is a very good chance that this mod won't activate properly, and it might cause weird things to happen in-game.\n\nDo you still wish to activate this mod?";
				if (MessageBox(ConflictText2,NULL,MB_YESNO | MB_ICONERROR) == IDNO ||
					MessageBox("Are you really sure that you want to do this?",NULL,MB_YESNO | MB_ICONQUESTION) == IDNO)
				{
					AutoInfo.Clear();
					return;
				}
				UpdateWindow();
			}
			else if (!PossibleText.IsEmpty())
			{
				PossibleText.Truncate(PossibleText.GetLength()-2);
				PossibleText += "),\nFLMM cannot guarantee that this mod will work correctly with those other activated mods.\nIt'll probably work, but there's a chance it might not.\n\nDo you still wish to activate this mod?";
				if (MessageBox(PossibleText,NULL,MB_YESNO | MB_ICONEXCLAMATION) == IDNO)
				{
					AutoInfo.Clear();
					return;
				}
				UpdateWindow();
			}
		}
	}

	ConflictText.Empty();
	UpdateData(FALSE);

	bModProcessingThreadActive = true;
	AfxBeginThread(&CFLModManagerDlg::ModProcessingThread, (LPVOID)this);
}

afx_msg LRESULT CFLModManagerDlg::ContinueAutomation(WPARAM state, LPARAM)
{
	if (state != AUTOFLMM_CONTINUE)
		AutoInfo.state = state;

	switch(AutoInfo.state)
	{
	case AUTOFLMM_START:
		if (AutoInfo.type == CAutomationInfo::Type::Toggle)
		{
			ModListCtrl.SetItemState(AutoInfo.GetMod(0).index, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
			ModListCtrl.EnsureVisible(AutoInfo.GetMod(0).index, FALSE);
			AutoInfo.state = AUTOFLMM_ACTIVATING;
			PostMessage(WM_COMMAND,IDC_PROCESS);
			return 0;
		}
		// Purposely fall through for the other states

	case AUTOFLMM_PREDEACTIVATING:
			//Deactivate all mods (except any specified mods) first
			for (int i=0;i<ModScript.GetCount();i++)
			{
				if (ModScript[i]->Activated)
				{
					bool foundDup = false;
					for (int j=0;j<AutoInfo.GetModCount();j++)
						if (AutoInfo.GetMod(j).index == i)
							foundDup = true;

					if (!foundDup)
					{
						ModListCtrl.SetItemState(i, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
						ModListCtrl.EnsureVisible(i, FALSE);
						PostMessage(WM_COMMAND,IDC_PROCESS);
						return 0;
					}
				}
			}
			AutoInfo.state = AUTOFLMM_ACTIVATING;
			// Purposely fall through, since no more mods need to be deactivated

	case AUTOFLMM_ACTIVATING:
		{
			if (AutoInfo.type == CAutomationInfo::Type::Toggle)
			{
				AutoInfo.Clear();

				if (ExitApp)
					PostMessage(WM_COMMAND, IDOK);
			}
			else
			{
				//Activate the specified mod(s)
				for (int i=0;i<AutoInfo.GetModCount();i++)
				{
					if (!ModScript[AutoInfo.GetMod(i).index]->Activated)
					{
						ModListCtrl.SetItemState(AutoInfo.GetMod(i).index, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
						ModListCtrl.EnsureVisible(AutoInfo.GetMod(i).index, FALSE);
						PostMessage(WM_COMMAND, IDC_PROCESS);
						return 0;
					}
				}

				//Now that all the proper mods have been activated, launch Freelancer or FLServer
				STARTUPINFO si;
				PROCESS_INFORMATION pi;

				ZeroMemory( &si, sizeof(si) );
				si.cb = sizeof(si);
				ZeroMemory( &pi, sizeof(pi) );

				CString CmdLine = ExeDir;
				if (AutoInfo.type == CAutomationInfo::Type::AALGame || AutoInfo.type == CAutomationInfo::Type::ALDGame)
					CmdLine += "Freelancer.exe";
				else if (AutoInfo.type == CAutomationInfo::Type::AALServer || AutoInfo.type == CAutomationInfo::Type::ALDServer)
					CmdLine += "flserver.exe";

				BOOL result = CreateProcess(NULL,CmdLine.GetBuffer(),NULL,NULL,false,NULL,NULL,ExeDir,&si,&pi);
				if (result)
				{
					if (AutoInfo.type == CAutomationInfo::Type::ALDGame || AutoInfo.type == CAutomationInfo::Type::ALDServer)
					{
						AfxBeginThread(FLExit,(LPVOID)pi.hProcess);
						AutoInfo.state = AUTOFLMM_WAITING;
						CloseWindow();
					}
					else
					{
						PostMessage(WM_COMMAND, IDOK);
						return 1;
					}
				}
				else
				{
					MessageBox("Error launching '" + CmdLine + "'!","Error",MB_OK);
					AutoInfo.Clear();
				}
			}
		}
		break;

	case AUTOFLMM_WAITING:
		if (AutoInfo.type == CAutomationInfo::Type::Toggle)
			AutoInfo.Clear();
		break;

	case AUTOFLMM_DEACTIVATING:
		for (int i=0;i<AutoInfo.GetModCount();i++)
		{
			if (ModScript[AutoInfo.GetMod(i).index]->Activated)
			{
				ModListCtrl.SetItemState(AutoInfo.GetMod(i).index, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
				ModListCtrl.EnsureVisible(AutoInfo.GetMod(i).index, FALSE);
				PostMessage(WM_COMMAND,IDC_PROCESS);

				return 0;
			}
		}

		AutoInfo.Clear();

		if (ExitApp)
			PostMessage(WM_COMMAND, IDOK);

		break;

	case AUTOFLMM_ERROR:
		theApp.AppRetVal = 1;

		AutoInfo.Clear();
		break;
	}

	return 0;
}

void CFLModManagerDlg::OnLvnItemchangedModlist(NMHDR *pNMHDR, LRESULT *pResult)
{
	if (bModProcessingThreadActive)
		return;

	int CurSel = ModListCtrl.GetNextItem(-1,LVNI_SELECTED);
	if (CurSel < 0)
	{
		ProcessBtn.EnableWindow(FALSE);
		DeleteBtn.EnableWindow(FALSE);
		return;
	}

	ProcessBtn.EnableWindow(TRUE);
	DeleteBtn.EnableWindow(TRUE);

	ConflictText.Empty();
	for (int i=0;i<ModScript.GetCount();i++)
	{
		if (Conflicts[i][CurSel] == 2)
		{
			if (ConflictText.IsEmpty())
				ConflictText = "This mod conflicts with the following mods: ";
			ConflictText += ModScript[i]->Header.Name + ", ";
		}
	}
	if (!ConflictText.IsEmpty())
	{
		ConflictText.Truncate(ConflictText.GetLength()-2);
	}
	CWnd::FromHandle(m_hWnd)->UpdateData(FALSE);

	if (!ModScript[CurSel]->Header.URL.IsEmpty())
	{
		ModLinkBtn.SetURL(ModScript[CurSel]->Header.URL);
		ModLinkBtn.ShowWindow(TRUE);
	}
	else
		ModLinkBtn.ShowWindow(FALSE);
	ModLinkBtn.Invalidate(TRUE);

	SetDlgItemText(IDC_AUTHORS, ModScript[CurSel]->Header.Author);
	SetDlgItemText(IDC_DESCRIPTION, ModScript[CurSel]->Header.Description);
	ReadmeBtn.EnableWindow(!ModScript[CurSel]->ReadmeLoc.IsEmpty());

	if (ModScript[CurSel]->Activated)
	{
		SetDlgItemText(IDC_PROCESS, "Deactivate mod");
		ProcessBtn.SetIcon(IDI_CANCEL,NULL);
	}
	else
	{
		SetDlgItemText(IDC_PROCESS, "Activate mod");
		ProcessBtn.SetIcon(IDI_OK,NULL);
	}
	
	ModListCtrl.SetFocus();

	if (pResult)
		*pResult = 0;
}

void CFLModManagerDlg::RefreshModList(void)
{
	CString tmp;

	CheckConflicts();

	int LastSel = ModListCtrl.GetNextItem(-1,LVNI_SELECTED);
	if (LastSel < 0)
		LastSel = 0;

	ModListCtrl.SetRedraw(FALSE);
	ModListCtrl.DeleteAllItems();

	LVITEM Item;
	for (int i=0;i<ModScript.GetCount();i++)
	{
		tmp = ModScript[i]->Header.Name;
		Item.mask = LVIF_TEXT | LVIF_IMAGE | LVIF_PARAM;
		Item.iItem = i;
		Item.lParam = i;
		Item.iSubItem = 0;
		Item.pszText = tmp.GetBuffer();
		Item.iImage = (ModScript[i]->Activated) ? 0 : 1;

		ModListCtrl.InsertItem(&Item);
	}

	if (ModListCtrl.GetItemCount() > 0)
	{
		ModListCtrl.SetItemState(LastSel, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
		ModListCtrl.EnsureVisible(LastSel, FALSE);
	}

	ModListCtrl.SetRedraw(TRUE);

	OnLvnItemchangedModlist(NULL,NULL);
}

bool CFLModManagerDlg::LoadMods(void)
{
	CWaitCursor wc;
	CFileFind finder;

	for (int i=0;i<ModScript.GetCount();i++)
		delete ModScript[i];
	ModScript.RemoveAll();

	if (!SetCurrentDirectory("mods"))
		return Log("Unable to find mods subdirectory!");

	BOOL bWorking = finder.FindFile();
	while (bWorking)
	{
		bWorking = finder.FindNextFile();

		// skip . and .. files, otherwise we'd recur infinitely!
		if (finder.IsDots())
			continue;

		if (finder.IsDirectory() && !finder.IsHidden())
		{
			CModScript* script = new CModScript();
			CString modpath = finder.GetFilePath();
			CString modname = finder.GetFileName();
			Log("Found mod: " + modpath);
			SetCurrentDirectory(modname);
			bool loaded = script->Load(modpath, modname);
			SetCurrentDirectory("..");
			if (!loaded)
			{
				Log("Unable to load mod!");
				delete script;
				ErrorLoading = true;
			}
			else
			{
				Log("'" + script->Header.Name + "' successfully loaded.");
				ModScript.Add(script);
			}
			LogSeparate();
		}
	}
	finder.Close();
	SetCurrentDirectory("..");

	RefreshModList();
	UpdateData(FALSE);

	return true;
}

bool CFLModManagerDlg::LoadMod(int CurSel)
{
	CWaitCursor wc;
	CString ScriptPath, ScriptTitle;

	ScriptPath = ModScript[CurSel]->ScriptDir;
	ScriptTitle = ModScript[CurSel]->ScriptDirTitle;

	if (!SetCurrentDirectory(ScriptPath))
	{
		return Log("Unable to find mods\\" + ScriptTitle + " subdirectory!");
	}

	CModScript* newMod = new CModScript();

	LogSeparate();
	Log("Reloading mod: " + ScriptPath);
	if (!newMod->Load(ScriptPath, ScriptTitle))
	{
		Log("Unable to reload mod!");
		delete newMod;
		ErrorLoading = true;
	}
	else
	{
		delete ModScript[CurSel];
		ModScript[CurSel] = newMod;
		Log("'" + ModScript[CurSel]->Header.Name + "' successfully reloaded.");
	}
	LogSeparate();

	SetCurrentDirectory("..\\..");

	RefreshModList();
	UpdateData(FALSE);

	return true;
}

bool CFLModManagerDlg::RestoreBackups()
{
	CFileFind finder;
	BOOL bWorking;
	CString tmp;
	CStringList RemList, DirList;
	bool rc = true;

	CWaitCursor wc;

	CStringArray mods;
	CArray<FILETIME> mods_ctime;

	// Find the list of mods, sort oldest to newest.
	bWorking = finder.FindFile(Directory + "flmmbak\\*");
	while (bWorking)
	{
		bWorking = finder.FindNextFile();
		if (finder.IsDirectory() && !finder.IsDots())
		{
			mods.Add(finder.GetFilePath());
			FILETIME ctime;
			finder.GetCreationTime(&ctime);
			mods_ctime.Add(ctime);
		}
	}
	finder.Close();

	for (int i = 0; i < mods.GetCount()-1; i++)
	{
		for (int j = i+1; j < mods.GetCount(); j++)
		{
			if (CompareFileTime(&mods_ctime[j], &mods_ctime[i]) < 0)
			{
				tmp = mods[j];
				mods[j] = mods[i];
				mods[i] = tmp;
				FILETIME ct = mods_ctime[j];
				mods_ctime[j] = mods_ctime[i];
				mods_ctime[i] = ct;
			}
		}
	}

	CMapStringToString files;
	CString fnew, fold;
	for (int i = 0; i < mods.GetCount(); i++)
	{
		// If the file list exists, assume it to be valid.
		CStringArray buffer;
		if (CModScript::ReadFile(mods[i] + "\\File.lst", buffer))
		{
			for (int j = 0; j < buffer.GetCount(); j++)
			{
				fnew = buffer[j];
				if (fnew[0] == '#')
				{
					fold.Empty();
					fnew.SetAt(0, '\\');
					fnew.Insert(0, GetSavedGameDir());
				}
				else if (fnew[0] == '*')
				{
					fnew.SetAt(0, '\\');
					fold = mods[i] + "\\SinglePlayer" + fnew;
					fnew.Insert(0, GetSavedGameDir());
				}
				else if (fnew[0] == '+')
				{
					fold.Empty();
					fnew.Delete(0);
					fnew.Insert(0, Directory);
				}
				else // space is removed by ReadFile
				{
					fold = mods[i] + '\\' + fnew;
					fnew.Insert(0, Directory);
				}
				fnew.MakeLower();
				CMapStringToString::CPair* cp = files.PLookup(fnew);
				if (cp == NULL)
					files[fnew] = fold;
			}
		}
		else
		{
			// No list, read the directory structure.
			rc = Log("Warning: '" + mods[i] + "' has no file list, renamed files will not be restored!");
			DirList.AddTail(mods[i]);
			while (!DirList.IsEmpty())
			{
				tmp = DirList.RemoveHead();
				bool SP = (tmp.Right(13).CompareNoCase("\\SinglePlayer") == 0);
				BOOL bWorking = finder.FindFile(tmp + "\\*");
				while (bWorking)
				{
					bWorking = finder.FindNextFile();
					if (finder.IsDirectory())
					{
						if (!finder.IsDots())
							DirList.AddTail(finder.GetFilePath());
					}
					else
					{
						fold = finder.GetFilePath();
						if (SP)
							fnew = GetSavedGameDir() + "\\" + finder.GetFileName();
						else
						{
							fnew = fold;
							fnew.Delete(Directory.GetLength(), mods[i].GetLength() - Directory.GetLength() + 1);
						}
						fnew.MakeLower();
						CMapStringToString::CPair* cp = files.PLookup(fnew);
						if (cp == NULL)
							files[fnew] = fold;
					}
				}
				finder.Close();
			}
		}
	}
	POSITION pos = files.GetStartPosition();
	while (pos != NULL)
	{
		files.GetNextAssoc(pos, fnew, fold);
		// A failed deactivation may have already moved it.
		if (fold.IsEmpty() || PathFileExists(fold))
		{
			MakeReadOnly(fnew, false);
			DeleteFile(fnew);
		}
		if (!fold.IsEmpty())
			MoveFile(fold, fnew);
	}
	files.RemoveAll();
	
	SHDeleteFile(Directory + "flmmbak", true);

	SHDeleteFile(ExeDir + "flmm*.dll", true);

	DirList.AddTail(Directory);
	while (!DirList.IsEmpty())
	{
		BOOL bWorking = finder.FindFile(DirList.RemoveHead() + "\\*");
		while (bWorking)
		{
			bWorking = finder.FindNextFile();
			if (finder.IsDirectory() && !finder.IsDots())
			{
				if (PathFileExists(finder.GetFileName() + "\\autodeletefolder.flmmbak"))
					RemList.AddTail(finder.GetFilePath());
				else
					DirList.AddTail(finder.GetFilePath());
			}
		}
		finder.Close();
	}
	while (!RemList.IsEmpty())
		SHDeleteFile(RemList.RemoveHead(), true);

	return rc;
}

void CFLModManagerDlg::OnBnClickedViewreadme()
{
	int CurSel = ModListCtrl.GetNextItem(-1,LVNI_SELECTED);
	if (CurSel < 0)
		return;

	if (ModScript[CurSel]->ReadmeLoc.IsEmpty())
		return;

	ShellExecute(m_hWnd,"open",ModScript[CurSel]->ReadmeLoc,"",ModScript[CurSel]->ScriptDir,SW_RESTORE);
}

void CFLModManagerDlg::OnFileExit()
{
	OnOK();
}

void CFLModManagerDlg::OnHelpAbout()
{
	CAboutDlg dlgAbout;
	dlgAbout.DoModal();
}

void CFLModManagerDlg::OnToolsRestorebackups()
{
	if (theApp.IsFreelancerRunning())
	{
		MessageBox("Please close Freelancer before restoring backups.");
		return;
	}
	if (theApp.IsFLServerRunning())
	{
		MessageBox("Please close FLServer before restoring backups.");
		return;
	}

	if (!RestoreBackups())
		MessageBox("Renamed files may not have been restored!", "Warning", MB_ICONEXCLAMATION);
	Log("Backups restored.");

	CString LastMod = CombineModNames();
	if (MoveSGs)
		MoveSavedGames("",LastMod);
	for (int i=0;i<ModScript.GetCount();i++)
		ModScript[i]->SetActivationState(false);
	RefreshModList();
	if (MoveSGs)
		MoveSavedGames(CombineModNames(),"");
}

void CFLModManagerDlg::OnHelpReadme()
{
	ShellExecute(m_hWnd,"open",theApp.AppDir + "readme.txt","",theApp.AppDir,SW_RESTORE);
}

void CFLModManagerDlg::OnFileLaunchfreelancer()
{
	if (!bModProcessingThreadActive)
	{
		ShellExecute(m_hWnd,"open",ExeDir + "Freelancer.exe","",ExeDir,SW_RESTORE);
		if (CloseFLMM)
			OnOK();
	}
}

void CFLModManagerDlg::OnFileLaunchflserver()
{
	if (!bModProcessingThreadActive)
	{
		ShellExecute(m_hWnd,"open",ExeDir + "flserver.exe","",ExeDir,SW_RESTORE);
		if (CloseFLMM)
			OnOK();
	}
}

void CFLModManagerDlg::CheckConflicts(void)
{
	for (int i = 0; i < numConflicts; i++)
		delete[] Conflicts[i];
	delete[] Conflicts;

	numConflicts = ModScript.GetCount();
	Conflicts = new BYTE*[numConflicts];

	for (int i=0;i<ModScript.GetCount();i++)
	{
		Conflicts[i] = new BYTE[ModScript.GetCount()];
		memset(Conflicts[i], 0, ModScript.GetCount());
		
		if (ModScript[i]->Activated)
		{
			for (int j=0;j<ModScript.GetCount();j++)
			{
				if (i != j)
				{
					Conflicts[i][j] = ModScript[i]->CheckForConflicts(ModScript[j]);
				}
			}
		}
	}
}

void CFLModManagerDlg::OnBnClickedDeletemod()
{
	int CurSel = ModListCtrl.GetNextItem(-1,LVNI_SELECTED);
	if (CurSel < 0)
		return;

	if (ModScript[CurSel]->Activated)
		return;

	CString Name = ModScript[CurSel]->Header.Name;

	if (MessageBox("Are you sure that you wish to delete '" + Name + "'?","Delete Mod",MB_YESNO | MB_ICONQUESTION) == IDNO)
		return;

	if (!SHDeleteFile(ModScript[CurSel]->ScriptDir,true))
	{
		Log("Error: unable to delete mod '" + Name + "'!");
		MessageBox("Unable to delete mod '" + Name + "'!");
		return;
	}
	LoadMods();
	RefreshModList();

	CString msg = "Mod '" + Name + "' deleted.";
	Log(msg);
	MessageBox(msg);
}

void CFLModManagerDlg::OnToolsOpenmodsfolder()
{
	ShellExecute(m_hWnd,"open",theApp.AppDir + "mods","",theApp.AppDir + "mods",SW_RESTORE);
}

void CFLModManagerDlg::OnToolsOpensavedgamefolder()
{
	ShellExecute(m_hWnd,"open",GetSavedGameDir(),"",GetSavedGameDir(),SW_RESTORE);
}

void CFLModManagerDlg::OnHelpHowdoimakeamodworkwithflmm()
{
	ShellExecute(m_hWnd,"open",theApp.AppDir + "howto.html","",theApp.AppDir,SW_RESTORE);
}

void CFLModManagerDlg::OnHelpViewf()
{
	ShellExecute(m_hWnd,"open",theApp.AppDir + "faq.html","",theApp.AppDir,SW_RESTORE);
}

void CFLModManagerDlg::OnToolsDeleteautosave()
{
	CString AutoSaveLoc = GetSavedGameDir() + "\\AutoSave.fl";

	if (PathFileExists(AutoSaveLoc))
	{
		if (MessageBox("This will delete the singleplayer AutoSave, which can cause Freelancer to crash when loading up.\nContinue?","Delete AutoSave",MB_YESNO) == IDNO)
			return;

		if (SHDeleteFile(AutoSaveLoc))
		{
			Log("AutoSave.fl deleted.");
		}
		else
		{
			MessageBox("Unable to delete '" + AutoSaveLoc + "'!");
		}
	}
	else
	{
		MessageBox("No AutoSave exists.");
	}
}

void CFLModManagerDlg::OnHelpCheckfornewversion()
{
	//ShellExecute(m_hWnd,"open","http://flmm.hopto.org","",theApp.AppDir,SW_RESTORE);
	//ShellExecute(m_hWnd,"open","http://flmm.fllistserver.com","",theApp.AppDir,SW_RESTORE);
	ShellExecute(m_hWnd,"open","http://forge.the-starport.net/projects/flmm/","",theApp.AppDir,SW_RESTORE);
}

void CFLModManagerDlg::OnNMCustomdrawModlist(NMHDR *pNMHDR, LRESULT *pResult)
{
	NMLVCUSTOMDRAW* pLVCD = reinterpret_cast<NMLVCUSTOMDRAW*>( pNMHDR );

	*pResult = CDRF_DODEFAULT;

	// If this is the beginning of the control's paint cycle, request
	// notifications for each item.

	if ( CDDS_PREPAINT == pLVCD->nmcd.dwDrawStage )
	{
		*pResult = CDRF_NOTIFYITEMDRAW;
	}
	else if ( CDDS_ITEMPREPAINT == pLVCD->nmcd.dwDrawStage )
	{
		COLORREF crText = DMColor;

		if (ModScript[pLVCD->nmcd.dwItemSpec]->Activated)
		{
			crText = AMColor;
		}
		else
		{
			for (int i=0;i<ModScript.GetCount();i++)
			{
				if (Conflicts[i][pLVCD->nmcd.dwItemSpec] == 1)
				{
					crText = PMColor;
				}
				else if (Conflicts[i][pLVCD->nmcd.dwItemSpec] == 2)
				{
					crText = IMColor;
					break;
				}
			}
		}

		// Store the color back in the NMLVCUSTOMDRAW struct.
		pLVCD->clrText = crText;

		// Tell Windows to paint the control itself.
		*pResult = CDRF_DODEFAULT;
	}
}

void CFLModManagerDlg::UpdateMenuChecks(void)
{
	CMenu *appMenu = GetMenu();
	appMenu = appMenu->GetSubMenu(1);

	appMenu->CheckMenuItem(ID_OPTIONS_SHOWSPLASHSCREEN,ShowSplash ? MF_CHECKED : MF_UNCHECKED);
	appMenu->CheckMenuItem(ID_OPTIONS_CLOSEFLMMWHENLAUNCHINGFREELANCERORFLSERVER,CloseFLMM ? MF_CHECKED : MF_UNCHECKED);
	appMenu->CheckMenuItem(ID_OPTIONS_MAKEMODIFIEDFILESREADONLY,MakeFilesReadOnly ? MF_CHECKED : MF_UNCHECKED);
	appMenu->CheckMenuItem(ID_OPTIONS_AUTOMATICALLYMOVESAVEDGAMES,MoveSGs ? MF_CHECKED : MF_UNCHECKED);
	appMenu->CheckMenuItem(ID_OPTIONS_ENABLESAVERESTORE,bEnableSaveRestore ? MF_CHECKED : MF_UNCHECKED);
	appMenu->CheckMenuItem(ID_OPTIONS_ENABLEMODCACHING,bEnableModCaching ? MF_CHECKED : MF_UNCHECKED);
	appMenu->CheckMenuItem(ID_OPTIONS_ENABLELINKING,bEnableLinking ? MF_CHECKED : MF_UNCHECKED);
	appMenu->CheckMenuItem(ID_OPTIONS_CHECKFORMODUPDATESONACTIVATING,bAutoCheckforUpdates ? MF_CHECKED : MF_UNCHECKED);
	appMenu->CheckMenuItem(ID_OPTIONS_USENEWLISTSERVER,bUseNewListserver ? MF_CHECKED : MF_UNCHECKED);
}

void CFLModManagerDlg::OnOptionsShowsplashscreen()
{
	ShowSplash = !ShowSplash;

	UpdateMenuChecks();
}

void CFLModManagerDlg::OnOptionsCloseflmm()
{
	CloseFLMM = !CloseFLMM;

	UpdateMenuChecks();
}

void CFLModManagerDlg::OnOptionsMakemodifiedfilesreadonly()
{
	MakeFilesReadOnly = !MakeFilesReadOnly;

	UpdateMenuChecks();
}

void CFLModManagerDlg::OnLvnItemActivateModlist(NMHDR *pNMHDR, LRESULT *pResult)
{
	OnBnClickedProcess();

	*pResult = 0;
}

void CFLModManagerDlg::OnOptionsAutomaticallymovesavedgames()
{
	for (int i=0;i<ModScript.GetCount();i++)
	{
		if (ModScript[i]->Activated)
		{
			MessageBox("Please deactivate all mods before changing this option.");
			return;
		}
	}

	MoveSGs = !MoveSGs;

	UpdateMenuChecks();
}

CString CFLModManagerDlg::GetSavedGameDir()
{
	CHAR MyDocDir[MAX_PATH];
	SHGetSpecialFolderPath(this->m_hWnd, MyDocDir, CSIDL_PERSONAL, TRUE);

	CString AutoSaveLoc = MyDocDir;

	AutoSaveLoc += "\\My Games\\Freelancer";
	if (!PathFileExists(AutoSaveLoc) && PathFileExists(AutoSaveLoc + " Trial"))
		AutoSaveLoc += " Trial";

	AutoSaveLoc += "\\Accts\\SinglePlayer";

	return AutoSaveLoc;
}

bool CFLModManagerDlg::ChangeFLDir(void)
{
	CFolderDialog dlg("Find Freelancer's folder:", Directory, this);
	if (dlg.DoModal() != IDOK)
		return false;

	Directory = dlg.GetFolderPath();
	return ValidateFLDir(true);
}

bool CFLModManagerDlg::ValidateFLDir(bool AskForFolder)
{
	if (Directory.IsEmpty())
		return ChangeFLDir();

	if (Directory[Directory.GetLength()-1] != '\\')
		Directory += '\\';
	CString tmpExeDir = Directory + "EXE\\";
	// This used to use freelancer.ini, but if an activation really failed, it might not exist.
	CString tmpFLIni = tmpExeDir + "ebueula.dll";
	if (PathFileExists(tmpFLIni))
	{
		ExeDir = tmpExeDir;
		FLIni = tmpExeDir + "freelancer.ini";

		CString link = theApp.AppDir + "linktest";
		if (CreateHardLink(link, FLIni, NULL))
		{
			if (IsReadOnly(link))
			{
				MakeReadOnly(link, false);
				DeleteFile(link);
				MakeReadOnly(FLIni);
			}
			else
				DeleteFile(link);
		}
		else
		{
			if (bEnableLinking)
				MessageBox("Linking has been disabled.", "Warning", MB_ICONINFORMATION);
			bEnableLinking = false;
			LinkState = MF_GRAYED;
			GetMenu()->CheckMenuItem(ID_OPTIONS_ENABLELINKING, MF_UNCHECKED);
			GetMenu()->EnableMenuItem(ID_OPTIONS_ENABLELINKING, MF_GRAYED);
		}
		return true;
	}

	if (AskForFolder)
	{
		if (MessageBox("Unable to find Freelancer's directory ('" + tmpFLIni + "' doesn't exist).\nDo you wish to locate Freelancer's directory yourself?",NULL,MB_YESNO) == IDYES)
			return ChangeFLDir();
	}
	return false;
}

void CFLModManagerDlg::OnOptionsChooseadifferentfreelancerdirectory()
{
	for (int i=0;i<ModScript.GetCount();i++)
	{
		if (ModScript[i]->Activated)
		{
			MessageBox("Please deactivate all mods (or do 'Tools/Restore Backups') before changing directories.");
			return;
		}
	}

	CString tmp = Directory;
	if (!ChangeFLDir())
		Directory = tmp;

	if (tmp != Directory)
		LoadMods();
}

void CFLModManagerDlg::OnChangecolorsDeactivatedmod()
{
	CColorDialog dlg(DMColor);
	if (dlg.DoModal() == IDOK)
	{
		DMColor = dlg.GetColor();
		ModListCtrl.RedrawWindow();
	}
}

void CFLModManagerDlg::OnChangecolorsActivatedmod()
{
	CColorDialog dlg(AMColor);
	if (dlg.DoModal() == IDOK)
	{
		AMColor = dlg.GetColor();
		ModListCtrl.RedrawWindow();
	}
}

void CFLModManagerDlg::OnChangecolorsPossiblyincompatiblemod()
{
	CColorDialog dlg(PMColor);
	if (dlg.DoModal() == IDOK)
	{
		PMColor = dlg.GetColor();
		ModListCtrl.RedrawWindow();
	}
}

void CFLModManagerDlg::OnChangecolorsIncompatiblemod()
{
	CColorDialog dlg(IMColor);
	if (dlg.DoModal() == IDOK)
	{
		IMColor = dlg.GetColor();
		ModListCtrl.RedrawWindow();
	}
}

afx_msg LRESULT CFLModManagerDlg::OnHyperlinkClick(WPARAM wparam, LPARAM lparam)
{
	switch(wparam)
	{
	case IDC_LAUNCHFL:
		OnFileLaunchfreelancer();
		break;
	case IDC_MODDOC:
		OnHelpHowdoimakeamodworkwithflmm();
		break;
	case IDC_FAQ:
		OnHelpViewf();
		break;
	case IDC_FLMMLINK:
		OnHelpCheckfornewversion();
		break;
	}
	return 0;
}

bool CFLModManagerDlg::MoveSavedGames(CString LastMod, CString NewMod)
{
	CString LastModDir,NewModDir;

	CString SGDir = GetSavedGameDir();
	if (!PathFileExists(SGDir))
		return false;

	SavedGameDirs[0] = SGDir;

	for (int i=0;i<3;i++)
	{
		if (SavedGameDirs[i].IsEmpty())
			continue;

		LastModDir = NewModDir = SavedGameDirs[i] + "\\";

		if (!LastMod.IsEmpty())
			LastModDir += LastMod + "\\";

		if (!NewMod.IsEmpty())
			NewModDir += NewMod + "\\";

		if (!SHMoveFile(LastModDir + "*", NewModDir, false))
			return false;

		if (!LastMod.IsEmpty())
		{
			RemoveDirectory(LastModDir);
		}
		else // !NewMod.IsEmpty()
			RemoveDirectory(NewModDir); // let that test if it's empty
	}

	return true;
}

CString CFLModManagerDlg::CombineModNames(void)
{
	CString CombinedName;
	CString ModOptions;
	CString Tmp;
	for (int i=0;i<ModScript.GetCount();i++)
	{
		if (ModScript[i]->Activated)
		{
			ModOptions.Empty();
			for (int j=0;j<ModScript[i]->ModOption.GetCount();j++)
			{
				if (!ModScript[i]->ModOption[j].SaveSafe)
				{
					if (!ModOptions.IsEmpty())
						ModOptions += '-';
					Tmp.Format("%d,%d",ModScript[i]->ModOption[j].Id,ModScript[i]->ModOption[j].selectedItem);
					ModOptions += Tmp;
				}
			}
			if (!ModScript[i]->Header.SaveSafe || !ModOptions.IsEmpty())
			{
				if (!CombinedName.IsEmpty())
					CombinedName += '_';
				CombinedName += ModScript[i]->ScriptDirTitle + "-" + ModOptions;
			}
		}
	}
	if (CombinedName.IsEmpty())
		CombinedName = "OriginalSavedGames";

	return CombinedName;
}

void CFLModManagerDlg::OnUser2folder()
{
	CFolderDialog dlg("Find user #2's saved game folder:", SavedGameDirs[1], this);
	if (dlg.DoModal() == IDOK)
	{	
		SavedGameDirs[1] = dlg.GetFolderPath();
	}
}

void CFLModManagerDlg::OnUser3folder()
{
	CFolderDialog dlg("Find user #3's saved game folder:", SavedGameDirs[2], this);
	if (dlg.DoModal() == IDOK)
	{	
		SavedGameDirs[2] = dlg.GetFolderPath();
	}
}
void CFLModManagerDlg::PostNcDestroy()
{
	CResizableDialog::PostNcDestroy();

	delete this;
}

void CFLModManagerDlg::OnOK()
{
	DestroyWindow();
}

void CFLModManagerDlg::OnCancel()
{
	if (bModProcessingThreadActive)
		AfxMessageBox("Please wait for the activation/deactivation process to finish before exiting FLMM.\nIt may take up to a couple minutes to complete.", MB_OK);
	else
		DestroyWindow();
}

BOOL CFLModManagerDlg::PreTranslateMessage(MSG* pMsg)
{
	static bool SpaceDown = false, SpaceDownML = false;
	static bool AppsDown = false, AppsDownML = false;

	if (m_hAccel)
	{
		if (::TranslateAccelerator(m_hWnd, m_hAccel, pMsg))
			return(TRUE);
	}

	if (pMsg->message == WM_KEYDOWN)
	{
		if (pMsg->wParam == VK_SPACE)
		{
			if (!SpaceDown && GetFocus() == &ModListCtrl)
			{
				SpaceDownML = true;
			}
			SpaceDown = true;
		}
		else if (pMsg->wParam == VK_APPS)
		{
			if (!AppsDown && GetFocus() == &ModListCtrl)
			{
				AppsDownML = true;
			}
			AppsDown = true;
		}
	}
	else if (pMsg->message == WM_KEYUP)
	{
		if (pMsg->wParam == VK_SPACE)
		{
			SpaceDown = false;
			if (SpaceDownML)
			{
				SpaceDownML = false;
				if (GetFocus() == &ModListCtrl)
				{
					OnBnClickedProcess();
					return TRUE;
				}
			}
		}
		else if (pMsg->wParam == VK_APPS)
		{
			AppsDown = false;
			if (AppsDownML)
			{
				AppsDownML = false;
				if (GetFocus() == &ModListCtrl)
				{
					LRESULT result;
					NMITEMACTIVATE ia;
					RECT r;
					ModListCtrl.GetItemRect(ModListCtrl.GetNextItem(-1, LVNI_SELECTED), &r, LVIR_LABEL);
					ia.ptAction.x = r.left;
					ia.ptAction.y = r.bottom;
					OnNMRclickModlist((NMHDR*)&ia, &result);
					return TRUE;
				}
			}
		}
	}

	return CResizableDialog::PreTranslateMessage(pMsg);
}

struct ExtractData
{
	CString caption;
	CString extractdir;
	ExtractWrapper* wrapper;
	CProgressDlg* ProgressDlg;
	int Extracted;
};

bool CFLModManagerDlg::InstallMod(CString Filename, bool bLoadMods)
{
	if (!Initialized)
		LoadMods();

	bool Install = false;
	if (Filename.IsEmpty())
		return true;

	ExtractWrapper *wrapper;
	if (LZMAExtractWrapper::SupportsFormat(Filename))
		wrapper = new LZMAExtractWrapper();
	else if (RarExtractWrapper::SupportsFormat(Filename))
		wrapper = new RarExtractWrapper();
	else if (ZipExtractWrapper::SupportsFormat(Filename) || Filename.Right(6).CompareNoCase(".flmod") == 0)
		wrapper = new ZipExtractWrapper();
	else
		return true;

	if (!PathFileExists(Filename))
	{
		delete wrapper;
		Log("Error: unable to find file '" + Filename + "'.");
		MessageBox("Unable to find file '" + Filename + "'.",NULL,MB_ICONERROR);
		return true;
	}

	if (!wrapper->Open(Filename))
	{
		delete wrapper;

		if (Filename.Right(6).CompareNoCase(".flmod") == 0)
		{
			wrapper = new LZMAExtractWrapper();
			if (!wrapper->Open(Filename))
			{
				delete wrapper;
				wrapper = new RarExtractWrapper();
				if (!wrapper->Open(Filename))
				{
					delete wrapper;
					wrapper = NULL;
				}
			}
		}
		else
			wrapper = NULL;
	}

	if (!wrapper)
	{
		Log("Error: archive '" + Filename + "' is not in a recognizable format (possibly corrupt).");
		MessageBox("Archive '" + Filename + "' is not in a recognizable format (possibly corrupt).",NULL,MB_ICONERROR);
		return true;
	}

	bool FileInRoot = false;
	CStringArray DirNames;
	CStringSet DirSet;
	for (int i=0;i<wrapper->GetFileCount();i++)
	{
		CString tmp = wrapper->GetFileName(i);
		CString ltmp = tmp;
		ltmp.MakeLower();
		if (!tmp.IsEmpty())
		{
			int Pos;
			if (!FileInRoot)
			{
				Pos = tmp.Find('\\');
				if (Pos >= 0)
				{
					CString dir = ltmp.Left(Pos);
					if (dir == "data" || dir == "dlls" || dir == "exe")
					{
						FileInRoot = true;
					}
					else if (!DirSet[dir])
					{
						DirSet.Add(dir);
						DirNames.Add(tmp.Left(Pos));
					}
				}
				else
				{
					FileInRoot = true;
				}
			}
			Pos = ltmp.ReverseFind('\\');							
			if (ltmp.Mid(Pos+1) == "installinfo.txt")
			{
				char *buf = NULL;
				if (wrapper->ExtractFile(i, &buf))
				{
					CModInformationDlg ModInfoDlg;
					ModInfoDlg.infoBuf = buf;
					delete[] buf;
					if (ModInfoDlg.DoModal() != IDOK)
					{
						wrapper->Close();
						delete wrapper;
						return true;
					}
				}
			}
		}
	}

	Install = true;
	int pos = Filename.ReverseFind('\\');
	CString ModName = Filename.Mid(pos+1);
	pos = ModName.ReverseFind('.');
	if (ModName.Mid(pos+1).CompareNoCase("flmod") == 0)
	{
		ModName.Truncate(pos);
		pos = ModName.ReverseFind('.');
	}
	if (pos >= 0)
	{
		CString ext = ModName.Mid(pos+1);
		ext.MakeLower();
		if (ext == "zip" || ext == "7z" || ext == "rar")
			ModName.Truncate(pos);
	}
	if (ModName.Right(3) == "[1]" || ModName.Right(3) == "[2]")
		ModName.Truncate(ModName.GetLength()-3);

	Filename = theApp.AppDir + "mods";
	if (FileInRoot || DirNames.IsEmpty())
	{
		DirNames.RemoveAll();
		DirNames.Add(ModName);
		Filename += "\\" + ModName;
	}
	bool new_mod = true;
	for (int i=0;i<DirNames.GetCount();i++)
	{
		CString ModLoc = theApp.AppDir + "mods\\" + DirNames[i];
		if (PathFileExists(ModLoc))
		{
			new_mod = false;
			bool asked = false;
			for (int j=0;j<ModScript.GetCount();j++)
			{
				if (ModScript[j]->Activated && ModScript[j]->ScriptDirTitle.CompareNoCase(DirNames[i]) == 0)
				{
					CString This_mod = (DirNames.GetCount() == 1) ? "This mod" : "A mod in this archive";
					if (::MessageBox(NULL,This_mod + " overwrites the activated mod '" + ModScript[j]->Header.Name + "'. Deactivate and continue?","Problem",MB_YESNO | MB_ICONQUESTION) == IDYES)
						Install = ModScript[j]->Deactivate(true) && ModScript[j]->Deactivate(false);
					else
						Install = false;
					asked = true;
					break;
				}
			}
			if (!asked)
			{
				CString The_mod = "The mod '" + DirNames[i] + "'";
				if (DirNames.GetCount() != 1)
					The_mod += " in this archive";
				if (MessageBox(The_mod + " will overwrite an existing mod.\nContinue?",NULL,MB_YESNO | MB_ICONQUESTION) == IDNO)
					Install = false;
			}
		}
	}
	if (Install)
	{
		CreateDirectory(Filename, NULL);

		CProgressDlg *ProgressDlg = new CProgressDlg();
		ExtractData data;
		data.caption = "Extracting mod archive '" + ModName + "'...";
		data.extractdir = Filename;
		data.wrapper = wrapper;
		data.ProgressDlg = ProgressDlg;
		data.Extracted = -1;
		AfxBeginThread(ExtractThread, &data);
		int rc = ProgressDlg->DoModal();
		delete ProgressDlg;

		if (rc == IDCANCEL)
		{
			CString msg = "Aborted: extraction of mod archive '" + ModName + "' cancelled at user's request. ";
			msg += (new_mod) ? "Mod deleted." : "Existing mod is now unstable!";
			Log(msg);
			if (new_mod)
			{
				for (int i=0;i<DirNames.GetCount();i++)
					SHDeleteFile(theApp.AppDir + "mods\\" + DirNames[i], true);
			}
			Install = false;
		}
		else if (data.Extracted > 0)
		{
			CString msg = "Mod archive '" + ModName + "' successfully extracted.";
			Log(msg);
			MessageBox(msg);
			UnzippedMod = 0;
		}
		else if (data.Extracted == 0)
		{
			CString msg = "Error: unable to extract any files from mod archive '" + ModName + "'.";
			Log(msg);
			MessageBox(msg);
		}
		else
		{
			CString msg = "Error: unable to extract a file from mod archive '" + ModName + "'. File possibly corrupt.";
			Log(msg);
			MessageBox(msg);
		}
	}

	wrapper->Close();
	delete wrapper;

	if (Install && bLoadMods)
	{
		ErrorLoading = false;
		if (!LoadMods())
			return false;

		if (UnzippedMod == 0)
		{
			UnzippedMod = -1;
			for (int i=0;i<ModScript.GetCount();i++)
			{
				if (ModScript[i]->ScriptDirTitle.CompareNoCase(DirNames[0]) == 0)
				{
					UnzippedMod = i;
					break;
				}
			}

			if (UnzippedMod >= 0)
			{
				ModListCtrl.SetItemState(UnzippedMod, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
				ModListCtrl.EnsureVisible(UnzippedMod, FALSE);
			}
			ModListCtrl.SetFocus();
		}
	}

	return true;
}

UINT /*static*/ CFLModManagerDlg::ExtractThread(LPVOID pParam)
{
	ExtractData* data = (ExtractData*)pParam;
	CProgressDlg* ProgressDlg = data->ProgressDlg;
	ExtractWrapper* wrapper = data->wrapper;

	// Wait for the dialog to be created.
	while (ProgressDlg->m_hWnd == NULL)
		Sleep(10);

	ProgressDlg->SetWindowText(data->caption);
	ProgressDlg->ProgressCtrl.SetPos(0);
	ProgressDlg->ProgressCtrl.SetRange(0,wrapper->GetFileCount());
	ProgressDlg->ProgressCtrl.SetStep(1);

	bool failed = false;
	int i;
	for (i=0;i<wrapper->GetFileCount();i++)
	{
		if (ProgressDlg->cancelled)
			break;

		try
		{
			ProgressDlg->InfoCtrl.SetWindowText(wrapper->GetFileName(i));

			if (!wrapper->ExtractFile(i, data->extractdir))
			{
				failed = true;
				break;
			}

			ProgressDlg->ProgressCtrl.StepIt();
			CString prog;
			prog.Format("%d%% (%d/%d)", (i+1) * 100 / wrapper->GetFileCount(), i+1, wrapper->GetFileCount());
			ProgressDlg->ProgressText.SetWindowText(prog); 
		}
		catch(CException *pEx)
		{
			failed = true;
			pEx->ReportError();
			pEx->Delete();
			break;
		}
	}
	if (!failed)
		data->Extracted = i;

	ProgressDlg->finished = true;
	return 0;
}

afx_msg LRESULT CFLModManagerDlg::ProcessCmdLine(WPARAM wparam, LPARAM lparam)
{
	if (bModProcessingThreadActive)
	{
		AfxMessageBox("Unable to process command line while activating/deactivating a mod.", MB_ICONEXCLAMATION);
		free((void*)wparam);
		return 1;
	}
	if (AutoInfo.state != AUTOFLMM_NONE)
	{
		AfxMessageBox("Unable to process command line while performing an automation task. Please wait for it to complete, then try again.", MB_ICONEXCLAMATION);
		free((void*)wparam);
		return 1;
	}

	CSplashFactory factory;
	CString ZipLoc, CmdLine((char*)wparam);
	free((void*)wparam);

	if (CmdLine[0] == '/')
	{
		CString cmd;
		int loc1 = CmdLine.Find("=\"");
		if (loc1 > 0)
		{
			cmd = CmdLine.Mid(1, loc1-1).MakeLower();

			if (cmd == "toggle")
				AutoInfo.type = CAutomationInfo::Type::Toggle;
			else if (cmd == "activateandlaunch" || cmd == "al")
				AutoInfo.type = CAutomationInfo::Type::AALGame;
			else if (cmd == "activateandlaunchserver" || cmd == "als")
				AutoInfo.type = CAutomationInfo::Type::AALServer;
			else if (cmd == "ald")
				AutoInfo.type = CAutomationInfo::Type::ALDGame;
			else if (cmd == "alsd")
				AutoInfo.type = CAutomationInfo::Type::ALDServer;
			else
			{
				MessageBox("Command line syntax error encountered: unknown command '" + cmd + "'.", NULL, MB_ICONEXCLAMATION);
				return 1;
			}

			int loc2 = CmdLine.Find('"', loc1+3);
			if (loc2 > 0)
			{
				CString argument = CmdLine.Mid(loc1+2, loc2 - (loc1+2));

				CString modname, buf;
				int optionId = 0, itemId = 0;
				std::vector<MSDataOption> options;
				int bReadingOptions = false;
				for (int i=0;i<=argument.GetLength();i++)
				{
					if (i == argument.GetLength() || argument[i] == ',')
					{
						if (bReadingOptions)
						{
							itemId = ToInt(buf.Trim());
							MSDataOption option = {optionId, itemId};
							options.push_back(option);
							optionId = 0;
							continue;
						}
						else if (modname.IsEmpty())
							modname = buf.Trim();
						
						AutoInfo.AddMod(modname, options);

						modname.Empty();
						buf.Empty();
					}
					else if (argument[i] == '[')
					{
						modname = buf.Trim();
						buf.Empty();

						options.clear();
						bReadingOptions = true;
					}
					else if (argument[i] == ':')
					{
						optionId = ToInt(buf.Trim());
						buf.Empty();
					}
					else if (argument[i] == ']')
					{
						itemId = ToInt(buf.Trim());
						MSDataOption option = {optionId, itemId};
						options.push_back(option);

						bReadingOptions = false;
						buf.Empty();
					}
					else
						buf += argument[i];
				}
			}
		}
	}
	else
	{
		ZipLoc = CmdLine;
		ZipLoc.Remove('\"');
	}

	if (ShowSplash && AutoInfo.GetModCount() <= 0 && !Initialized
		&& ZipLoc.Right(6).CompareNoCase(".flmod") != 0
		&& ZipLoc.Right(4).CompareNoCase(".zip") != 0
		&& ZipLoc.Right(4).CompareNoCase(".rar") != 0
		&& ZipLoc.Right(3).CompareNoCase(".7z") != 0)
	{
		if (!factory.Create(RUNTIME_CLASS(CMySplashWnd)))
		{	
			AfxMessageBox("Failed to create splash screen", MB_ICONSTOP);
			return 1;
		}
	}
	DWORD StartTime = GetTickCount();

	if (!InstallMod(ZipLoc))
	{
		return 1;
	}
	if (ErrorLoading)
	{
		factory.Close();
		MessageBox("There was a problem while loading one or more mods. Please read the log for more information.");
		ErrorLoading = false;

		int loc = LogString.Find("\r\nError");
		if (loc >= 0)
		{
			int lineNumber = LogCtrl.LineFromChar(loc);
			if (lineNumber >= 0)
				LogCtrl.LineScroll(lineNumber - LogCtrl.GetFirstVisibleLine());
		}
	}

	if (ShowSplash && !factory.IsClosed())
	{
		DWORD EndTime = GetTickCount();
		if (EndTime-StartTime < 1400)
			Sleep(1400-(EndTime-StartTime));
		factory.Close();
	}

	AutoInfo.CalculateIndices(ModScript);
	if (AutoInfo.GetModCount() > 0)
	{
		ExitApp = !Initialized;

		return ContinueAutomation(AUTOFLMM_START);
	}

	ModListCtrl.SetFocus();

	return 0;
}

void CFLModManagerDlg::OnOptionsEnablesaverestore()
{
	if (bEnableSaveRestore)
		bEnableSaveRestore = false;
	else
	{
		bEnableSaveRestore = true;
		EnableSaveRestore("Freelancer Mod Manager",TRUE);
	}

	UpdateMenuChecks();
}

void CFLModManagerDlg::OnOptionsEnablemodcaching()
{
	for (int i=0;i<ModScript.GetCount();i++)
	{
		if (ModScript[i]->Activated)
		{
			MessageBox("Please deactivate all mods before toggling this feature");
			return;
		}
	}

	if (bEnableModCaching)
	{
		bEnableModCaching = false;

		if (PathFileExists(Directory + "DATA\\cache"))
			if (MessageBox("Do you wish to delete the existing cache files?", NULL, MB_YESNO | MB_ICONQUESTION) == IDYES)
				OnToolsClearmodcache();
	}
	else
		bEnableModCaching = true;

	UpdateMenuChecks();
}

void CFLModManagerDlg::OnOptionsEnableLinking()
{
	bEnableLinking ^= true;

	UpdateMenuChecks();
}

void CFLModManagerDlg::OnNMRclickModlist(NMHDR *pNMHDR, LRESULT *pResult)
{
	CMenu ModMenu;
	LPNMITEMACTIVATE pNMLV = reinterpret_cast<LPNMITEMACTIVATE>(pNMHDR);
	ModListCtrl.ClientToScreen(&pNMLV->ptAction);

	int CurSel = ModListCtrl.GetNextItem(-1,LVNI_SELECTED);
	if (CurSel < 0)
		return;

	ModMenu.CreatePopupMenu();
	ModMenu.AppendMenu(MF_STRING,ID_MM_SHOWMODFOLDER,"Open mod's &folder");
	ModMenu.AppendMenu(bModProcessingThreadActive ? MF_GRAYED : MF_STRING,ID_MM_VIEWMODSTATS,"View mod's &statistics");

	bool enableClearCache = !bModProcessingThreadActive && !ModScript[CurSel]->Activated && PathFileExists(Directory + "DATA\\cache\\" + ModScript[CurSel]->ScriptDirTitle);
	ModMenu.AppendMenu(enableClearCache ? MF_STRING : MF_GRAYED, ID_MM_CLEARMODSCACHE, "&Clear mod's cache");

	DWORD style = (ModScript[CurSel]->Header.ModUpdateURL.IsEmpty()) ? MF_GRAYED : MF_STRING;
	ModMenu.AppendMenu(style,ID_MM_MODUPDATE,"Check for mod &updates");
	
	ModMenu.AppendMenu(bModProcessingThreadActive ? MF_GRAYED : MF_STRING,ID_MM_MODRELOAD,"&Reload mod");
	ModMenu.AppendMenu(bModProcessingThreadActive || ModScript[CurSel]->Activated ? MF_GRAYED : MF_STRING,ID_MM_MODANALYZE,"&Analyze mod");

	ModMenu.TrackPopupMenu(TPM_LEFTALIGN | TPM_RIGHTBUTTON, pNMLV->ptAction.x, pNMLV->ptAction.y, this);

	*pResult = 0;
}

afx_msg void CFLModManagerDlg::OnModMenuShowFolder()
{
	int CurSel = ModListCtrl.GetNextItem(-1,LVNI_SELECTED);
	if (CurSel < 0)
		return;

	ShellExecute(m_hWnd,"open",ModScript[CurSel]->ScriptDir,"",ModScript[CurSel]->ScriptDir,SW_RESTORE);
}

afx_msg void CFLModManagerDlg::OnModMenuViewStats()
{
	int CurSel = ModListCtrl.GetNextItem(-1,LVNI_SELECTED);
	if (CurSel < 0)
		return;
	CModScript* CurMod = ModScript[CurSel];

	CString Stats = "Name: ";
	Stats += CurMod->Header.Name;
	Stats += "\nMod version: ";
	Stats += (CurMod->Header.ModVersion == 0) ? "n/a" : DtoCS(CurMod->Header.ModVersion);
	Stats += "\nMinimum FLMM version: ";
	Stats += DtoCS(CurMod->Header.Version);
	Stats += "\nSave-safe: ";
	Stats += (CurMod->Header.SaveSafe) ? "true" : "false";
	Stats += "\nExclusive: ";
	Stats += (CurMod->Header.Exclusive) ? "true" : "false",
	Stats += "\nMod update: ";
	Stats += (CurMod->Header.ModUpdateURL.IsEmpty()) ? "false" : "true";
	Stats += '\n';

	if (!CurMod->ModOption.IsEmpty())
	{
		Stats += "\n# of mod options: ";
		Stats += ItoCS(CurMod->ModOption.GetCount());
	}

	int skipped = 0;
	int copied = 0, renamed = 0;
	int section = 0, file = 0;
	for (int i = 0; i < CurMod->Data.GetCount(); i++)
	{
		if (CurMod->Activated && CurMod->Data[i].Skip)
			skipped++;
		else if (CurMod->Data[i].MethodType == COPYFILE)
			copied++;
		else if (CurMod->Data[i].MethodType == RENAMEFILE)
			renamed++;
		else if (CurMod->Data[i].Section.IsEmpty())
		{
			if (CurMod->Data[i].MethodType == FILETRANSFORM)
				file += CurMod->Data[i].Dest[0].GetCount();
			else
				file += CurMod->Data[i].Dest.GetCount();
		}
		else
			section += CurMod->Data[i].Section.GetCount();
	}

	Stats += "\n# of internal data sections: ";
	Stats += ItoCS(CurMod->Data.GetCount() - skipped);

	if (copied != 0)
	{
		Stats += "\n# of copied files: ";
		Stats += ItoCS(copied);
	}
	if (renamed != 0)
	{
		Stats += "\n# of renamed files: ";
		Stats += ItoCS(renamed);
	}
	if (section != 0)
	{
		Stats += "\n# of section searches: ";
		Stats += ItoCS(section);
	}
	if (file != 0)
	{
		Stats += "\n# of file searches: ";
		Stats += ItoCS(file);
	}

	if (CurMod->ResourceDataStr.GetCount() + CurMod->ResourceDataXml.GetCount() != 0)
	{
		Stats += "\n# of resource tags: ";
		Stats += ItoCS(CurMod->ResourceDataStr.GetCount() + CurMod->ResourceDataXml.GetCount());
		Stats += " (";
		if (CurMod->ResourceDataStr.GetCount() != 0)
		{
			if (CurMod->ResourceDataXml.GetCount() != 0)
			{
				Stats += ItoCS(CurMod->ResourceDataStr.GetCount());
				Stats += ' ';
			}
			Stats += "string";
		}
		if (CurMod->ResourceDataXml.GetCount() != 0)
		{
			if (CurMod->ResourceDataStr.GetCount() != 0)
			{
				Stats += ", ";
				Stats += ItoCS(CurMod->ResourceDataXml.GetCount());
				Stats += ' ';
			}
			Stats += "xml";
		}
		Stats += ')';
	}

	MessageBox(Stats);
}

afx_msg void CFLModManagerDlg::OnModMenuClearModsCache()
{
	int CurSel = ModListCtrl.GetNextItem(-1,LVNI_SELECTED);
	if (CurSel < 0)
		return;

	if (!SHDeleteFile(Directory + "DATA\\cache\\" + ModScript[CurSel]->ScriptDirTitle, true))
		MessageBox("Unable to clear mod's cache!", NULL, MB_ICONEXCLAMATION);
}

afx_msg void CFLModManagerDlg::OnModMenuModUpdate()
{
	int CurSel = ModListCtrl.GetNextItem(-1,LVNI_SELECTED);
	if (CurSel < 0)
		return;

	if (ModScript[CurSel]->Header.ModUpdateURL.IsEmpty())
	{
		Log("Error: No mod update URL found!");
		LogSeparate();
		return;
	}

	if (ModScript[CurSel]->Activated)
	{
		MessageBox("Error: Deactivate the mod first.");
		return;
	}
	
	double update = ModUpdater.UpdateMod(CurSel);
	if (update >= 0)
	{
		CString msg;
		if (update == 0)
			msg = "Mod is already up-to-date!";
		else
			msg = "Mod updated to v" + DtoCS(update) + "!";
		MessageBox(msg, NULL, MB_ICONASTERISK);
		if (update != 0)
		{
			LoadMod(CurSel);
			if (ErrorLoading)
			{
				MessageBox("There was a problem while reloading the mod. Please read the log for more information.");
				ErrorLoading = false;
			}
		}
	}
	else if (update == -1)
	{
		MessageBox("Mod update failed! Please read the log for more information.", NULL, MB_ICONHAND);
	}
	LogSeparate();
}

afx_msg void CFLModManagerDlg::OnModMenuModReload()
{
	int CurSel = ModListCtrl.GetNextItem(-1,LVNI_SELECTED);
	if (CurSel < 0)
		return;
	LoadMod(CurSel);
	if (ErrorLoading)
	{
		MessageBox("There was a problem while reloading the mod. Please read the log for more information.");
		ErrorLoading = false;
	}
	LogSeparate();
}

afx_msg void CFLModManagerDlg::OnModMenuModAnalyze()
{
	CModScript::Analyze = true;
	OnBnClickedProcess();
	if (!bModProcessingThreadActive)
	{
		LogSeparate();
		CModScript::Analyze = false;
	}
}

void CFLModManagerDlg::OnToolsClearmodcache()
{
	for (int i=0;i<ModScript.GetCount();i++)
	{
		if (ModScript[i]->Activated)
		{
			MessageBox("Please deactivate all mods first.");
			return;
		}
	}

	CString cacheDir = Directory + "DATA\\cache";
	if (PathFileExists(cacheDir))
		MessageBox(SHDeleteFile(cacheDir, true) ? "Mod cache cleared." : "Unable to clear mod cache!");
	else
		MessageBox("Mod cache is already empty.");
}

void CFLModManagerDlg::OnToolsReloadmods()
{
	LoadMods();
	if (ErrorLoading)
	{
		MessageBox("There was a problem while loading one or more mods. Please read the log for more information.");
		ErrorLoading = false;
	}
}

void CFLModManagerDlg::OnToolsCreateVersionXML()
{
	int CurSel = ModListCtrl.GetNextItem(-1,LVNI_SELECTED);
	if (CurSel < 0)
		return;

	if (MessageBox("Create update for '" + ModScript[CurSel]->Header.Name + "'?", NULL, MB_YESNO | MB_ICONQUESTION) == IDYES)
	{
		Log("Creating update for '" + ModScript[CurSel]->Header.Name + "'...");
		
		if (ModScript[CurSel]->Header.ModVersion <= 0)
		{
			Log("Error: No mod version found!");
			LogSeparate();
			MessageBox("No mod version found!");
			return;
		}
		if (ModScript[CurSel]->Header.ModUpdateURL.IsEmpty())
		{
			Log("Error: No mod update URL found!");
			LogSeparate();
			MessageBox("No mod update URL found!");
			return;
		}

		int deletedCnt, addedCnt, modifiedCnt;
		double prevVer = ModUpdater.CreateStruct(CurSel, deletedCnt, addedCnt, modifiedCnt);
		if (prevVer)
		{
			Log("Done!");
			CString msg;
			msg.Format("Created updated for '%s' from v%s to v%s.\n"
					   "\n"
					   "Files deleted: %d\n"
					   "Files added: %d\n"
					   "Files changed: %d",
					   ModScript[CurSel]->Header.Name,
					   DtoCS(prevVer), DtoCS(ModScript[CurSel]->Header.ModVersion),
					   deletedCnt, addedCnt, modifiedCnt);
			MessageBox(msg);
		}
		else
			MessageBox("Mod update failed! Please read the log for more information.");
		LogSeparate();
	}
}

void CFLModManagerDlg::OnOptionsCheckformodupdatesonactivating()
{
	bAutoCheckforUpdates = !bAutoCheckforUpdates;

	UpdateMenuChecks();
}

void CFLModManagerDlg::OnOptionsUsenewlistserver()
{
	bUseNewListserver = !bUseNewListserver;

	UpdateMenuChecks();

	if (bUseNewListserver)
		ReplaceListserver();
}

void CFLModManagerDlg::ReplaceListserver()
{
	CStdioFile myFile;
	CFileException fileException;
	CStringArray ContentBuffer;
	CString buffer;

	if (myFile.Open(FLIni,CStdioFile::modeRead,&fileException))
	{
		int fllistserver = -1;
		while (myFile.ReadString(buffer))
		{
			int hostname = buffer.Find("hostname");
			if (hostname >= 0)
			{
				if (buffer.Find("gun.fllistserver.com") < 0)
				{
					int semicolon = buffer.Find(';');
					if ( (semicolon < 0) || (semicolon > hostname) )
					{
						buffer = ";;;" + buffer;
					}
					fllistserver = ContentBuffer.Add(buffer);
				}
				else
				{
					// It already exists (commented or not), do nothing.
					fllistserver = -1;
					break;
				}
			}
			else
			{
				ContentBuffer.Add(buffer);
			}
		}

		myFile.Close();

		if (fllistserver != -1)
		{
			ContentBuffer.InsertAt(fllistserver+1, "hostname = gun.fllistserver.com                      ; www.fllistserver.com" );
			bool bReadOnly = IsReadOnly(FLIni);
			if (!CModScript::WriteFile(FLIni,ContentBuffer,&buffer))
				Log(buffer);
			if (bReadOnly)
				MakeReadOnly(FLIni, true);
		}
	}
	else
	{
		fileException.ReportError();
		Logf("Can't open file %s, error %u.", FLIni, fileException.m_cause);
	}
}

void CFLModManagerDlg::OnToolsEraselog()
{
	if (!ClearLog())
		Log("Failed to erase log.");
}
