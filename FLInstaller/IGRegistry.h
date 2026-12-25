// Freelancer Mod Manager
// Copyright (C) 2003-2011 Matthew Lieder, Kevin 'Crazy' Köllner, Jason Hood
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

#ifndef CIGRegistryHeader
#define CIGRegistryHeader


#define WIN32_LEAN_AND_MEAN		// Exclude rarely-used stuff from Windows headers

//#include <stdio.h>
//#include <string.h>
#include <windows.h>

#define USEMFC

class CIGRegistry
{
public:
#ifndef USEMFC
	bool CreateKey(LPCTSTR KeyName);
	bool DeleteKey(LPCTSTR KeyName);
	bool DeleteValue(LPCTSTR ValueName);
	bool KeyExists(LPCTSTR KeyName);
	bool ReadString(LPCTSTR ValueName, LPCTSTR Value, DWORD MaxLength = 200);
	bool WriteString(LPCTSTR ValueName, LPCTSTR Value);
	bool ReadInt(LPCTSTR ValueName, int *Value);
	bool WriteInt(LPCTSTR ValueName, int Value);
	bool ReadBool(LPCTSTR ValueName, BOOL *Value);
	bool WriteBool(LPCTSTR ValueName, BOOL Value);
	bool DownLevel(LPCTSTR SubKey,bool CreateKeyIfNonExistent = false);
	CIGRegistry(HKEY RootKey = HKEY_LOCAL_MACHINE, LPCTSTR FirstSubKey = "Software");
#else
	bool CreateKey(CString KeyName);
	bool DeleteKey(CString KeyName);
	bool DeleteValue(CString ValueName);
	bool KeyExists(CString KeyName);
	bool ReadString(CString ValueName, CString &Value);
	bool WriteString(CString ValueName, CString Value);
	bool ReadInt(CString ValueName, int *Value);
	bool WriteInt(CString ValueName, int Value);
	bool ReadDWORD(CString ValueName, DWORD *Value);
	bool WriteDWORD(CString ValueName, DWORD Value);
	bool ReadBool(CString ValueName, BOOL *Value);
	bool WriteBool(CString ValueName, BOOL Value);
	bool ReadBool(CString ValueName, bool *Value);
	bool ReadStringArray(CString ValueName, CStringArray &Value);
	bool WriteStringArray(CString ValueName, const CStringArray &Value);
	bool DownLevel(CString SubKey,bool CreateKeyIfNonExistent = false);
	CIGRegistry(HKEY RootKey = HKEY_LOCAL_MACHINE, CString FirstSubKey = "Software", bool WriteAccess = true);
#endif

	void UpLevel();
	~CIGRegistry();

private:
	HKEY	key[100];
	int		CurPos;
	bool	WriteAccess;

};

#endif
