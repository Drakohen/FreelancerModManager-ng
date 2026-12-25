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

#include "stdafx.h"
#include "IGRegistry.h"

CIGRegistry::~CIGRegistry()
{
	for (int i=CurPos;i>=0;i--)
		RegCloseKey(key[i]);
}

void CIGRegistry::UpLevel()
{
	RegCloseKey(key[CurPos]);
	key[CurPos--] = NULL;
}

#ifndef USEMFC
CIGRegistry::CIGRegistry(HKEY RootKey, LPCTSTR FirstSubKey)
{
	for (int i=0;i<100;i++)
		key[i] = NULL;
	CurPos = 0;
	WriteAccess = true;

	RegOpenKeyEx(RootKey,FirstSubKey,NULL,KEY_READ | KEY_WRITE,&key[CurPos]);
}

bool CIGRegistry::DownLevel(LPCTSTR SubKey,bool Create)
{
	LONG RetVal = RegOpenKeyEx(key[CurPos],SubKey,NULL,KEY_READ | KEY_WRITE,&key[CurPos+1]);

	if (RetVal == ERROR_SUCCESS)
	{
		CurPos++;
		return true;
	}

	if (Create)
	{
		return CreateKey(SubKey);
	}

	return false;
}

bool CIGRegistry::CreateKey(LPCTSTR KeyName)
{
	LONG RetVal = RegCreateKeyEx(key[CurPos],KeyName,NULL,"",NULL,KEY_READ | KEY_WRITE,NULL,&key[CurPos+1],NULL);

	if (RetVal == ERROR_SUCCESS)
	{
		CurPos++;
		return true;
	}

	return false;
}

bool CIGRegistry::DeleteKey(LPCTSTR KeyName)
{
	LONG RetVal = RegDeleteKey(key[CurPos],KeyName);

	return (RetVal == ERROR_SUCCESS);
}

bool CIGRegistry::DeleteValue(LPCTSTR ValueName)
{
	LONG RetVal = RegDeleteValue(key[CurPos],ValueName);

	return (RetVal == ERROR_SUCCESS);
}

bool CIGRegistry::ReadString(LPCTSTR ValueName, LPCTSTR Value, DWORD MaxLength)
{
	LONG RetVal = RegQueryValueEx(key[CurPos],ValueName,NULL,NULL,(unsigned char*)Value,&MaxLength);

	if (RetVal == ERROR_SUCCESS)
		return true;

	if (RetVal == ERROR_FILE_NOT_FOUND)
	{
		OutputDebugString("Error! Couldn't find string value '");
		OutputDebugString(ValueName);
		OutputDebugString("'\n");
	}

	return false;
}

bool CIGRegistry::WriteString(LPCTSTR ValueName, LPCTSTR Value)
{
	LONG RetVal = RegSetValueEx(key[CurPos],ValueName,NULL,REG_SZ,(unsigned char*)Value,(DWORD)(strlen(Value)+1));

	return (RetVal == ERROR_SUCCESS);
}

bool CIGRegistry::ReadInt(LPCTSTR ValueName, int *Value)
{
	DWORD Size = sizeof(int);
	LONG RetVal = RegQueryValueEx(key[CurPos],ValueName,NULL,NULL,(unsigned char*)Value,&Size);

	if (RetVal == ERROR_SUCCESS)
		return true;

	if (RetVal == ERROR_FILE_NOT_FOUND)
	{
		OutputDebugString("Error! Couldn't find string value '");
		OutputDebugString(ValueName);
		OutputDebugString("'\n");
	}

	return false;
}

bool CIGRegistry::WriteInt(LPCTSTR ValueName, int Value)
{
	LONG RetVal = RegSetValueEx(key[CurPos],ValueName,NULL,REG_DWORD,(BYTE*)&Value,sizeof(int));

	return (RetVal == ERROR_SUCCESS);
}

bool CIGRegistry::ReadBool(LPCTSTR ValueName, BOOL *Value)
{
	DWORD Size = sizeof(BOOL);
	LONG RetVal = RegQueryValueEx(key[CurPos],ValueName,NULL,NULL,(unsigned char*)Value,&Size);

	if (RetVal == ERROR_SUCCESS)
		return true;

	if (RetVal == ERROR_FILE_NOT_FOUND)
	{
		OutputDebugString("Error! Couldn't find string value '");
		OutputDebugString(ValueName);
		OutputDebugString("'\n");
	}

	return false;
}

bool CIGRegistry::WriteBool(LPCTSTR ValueName, BOOL Value)
{
	LONG RetVal = RegSetValueEx(key[CurPos],ValueName,NULL,REG_DWORD,(BYTE*)&Value,sizeof(int));

	return (RetVal == ERROR_SUCCESS);
}

bool CIGRegistry::KeyExists(LPCTSTR KeyName)
{
	LONG RetVal = RegOpenKeyEx(key[CurPos],KeyName,NULL,KEY_READ | KEY_WRITE,&key[CurPos+1]);
	RegCloseKey(key[CurPos+1]);

	return (RetVal == ERROR_SUCCESS);
}

#else
CIGRegistry::CIGRegistry(HKEY RootKey, CString FirstSubKey, bool WriteAccess)
{
	for (int i=0;i<100;i++)
		key[i] = NULL;
	CurPos = 0;
	this->WriteAccess = WriteAccess;

	DWORD access = (WriteAccess) ? (KEY_READ | KEY_WRITE) : KEY_READ;
	RegOpenKeyEx(RootKey,FirstSubKey,NULL,access,&key[CurPos]);
}

bool CIGRegistry::DownLevel(CString SubKey,bool Create)
{
	DWORD access = WriteAccess ? (KEY_READ | KEY_WRITE) : KEY_READ;
	LONG RetVal = RegOpenKeyEx(key[CurPos],SubKey,NULL,access,&key[CurPos+1]);

	if (RetVal == ERROR_SUCCESS)
	{
		CurPos++;
		return true;
	}

	if (Create && WriteAccess)
	{
		return CreateKey(SubKey);
	}

	return false;
}

bool CIGRegistry::CreateKey(CString KeyName)
{
	LONG RetVal = RegCreateKeyEx(key[CurPos],KeyName,NULL,"",NULL,KEY_READ | KEY_WRITE,NULL,&key[CurPos+1],NULL);

	if (RetVal == ERROR_SUCCESS)
	{
		CurPos++;
		return true;
	}

	return false;
}

bool CIGRegistry::DeleteKey(CString KeyName)
{
	LONG RetVal = RegDeleteKey(key[CurPos],KeyName);

	return (RetVal == ERROR_SUCCESS);
}

bool CIGRegistry::DeleteValue(CString ValueName)
{
	LONG RetVal = RegDeleteValue(key[CurPos],ValueName);

	return (RetVal == ERROR_SUCCESS);
}

bool CIGRegistry::ReadString(CString ValueName, CString &Value)
{
	DWORD MaxLength;
	LONG RetVal = RegQueryValueEx(key[CurPos],ValueName,NULL,NULL,NULL,&MaxLength);
	if (RetVal == ERROR_SUCCESS)
	{
		RegQueryValueEx(key[CurPos],ValueName,NULL,NULL,(unsigned char*)Value.GetBufferSetLength(MaxLength-1),&MaxLength);
		return true;
	}

	if (RetVal == ERROR_FILE_NOT_FOUND)
	{
		OutputDebugString("Error! Couldn't find string value '");
		OutputDebugString(ValueName);
		OutputDebugString("'\n");
	}

	return false;
}

bool CIGRegistry::WriteString(CString ValueName, CString Value)
{
	LONG RetVal = RegSetValueEx(key[CurPos],ValueName,NULL,REG_SZ,(unsigned char*)Value.GetString(),(DWORD)(Value.GetLength()+1));

	return (RetVal == ERROR_SUCCESS);
}

bool CIGRegistry::ReadInt(CString ValueName, int *Value)
{
	DWORD Size = sizeof(int);
	LONG RetVal = RegQueryValueEx(key[CurPos],ValueName,NULL,NULL,(unsigned char*)Value,&Size);

	if (RetVal == ERROR_SUCCESS)
		return true;

	if (RetVal == ERROR_FILE_NOT_FOUND)
	{
		OutputDebugString("Error! Couldn't find int value '");
		OutputDebugString(ValueName);
		OutputDebugString("'\n");
	}

	return false;
}

bool CIGRegistry::WriteInt(CString ValueName, int Value)
{
	LONG RetVal = RegSetValueEx(key[CurPos],ValueName,NULL,REG_DWORD,(BYTE*)&Value,sizeof(int));

	return (RetVal == ERROR_SUCCESS);
}

bool CIGRegistry::ReadDWORD(CString ValueName, DWORD *Value)
{
	DWORD Size = sizeof(DWORD);
	LONG RetVal = RegQueryValueEx(key[CurPos],ValueName,NULL,NULL,(unsigned char*)Value,&Size);

	if (RetVal == ERROR_SUCCESS)
		return true;

	if (RetVal == ERROR_FILE_NOT_FOUND)
	{
		OutputDebugString("Error! Couldn't find DWORD value '");
		OutputDebugString(ValueName);
		OutputDebugString("'\n");
	}

	return false;
}

bool CIGRegistry::WriteDWORD(CString ValueName, DWORD Value)
{
	LONG RetVal = RegSetValueEx(key[CurPos],ValueName,NULL,REG_DWORD,(BYTE*)&Value,sizeof(int));

	return (RetVal == ERROR_SUCCESS);
}

bool CIGRegistry::ReadBool(CString ValueName, BOOL *Value)
{
	DWORD Size = sizeof(BOOL);
	LONG RetVal = RegQueryValueEx(key[CurPos],ValueName,NULL,NULL,(unsigned char*)Value,&Size);

	if (RetVal == ERROR_SUCCESS)
		return true;

	if (RetVal == ERROR_FILE_NOT_FOUND)
	{
		OutputDebugString("Error! Couldn't find bool value '");
		OutputDebugString(ValueName);
		OutputDebugString("'\n");
	}

	return false;
}

bool CIGRegistry::ReadBool(CString ValueName, bool *Value)
{
	BOOL value;
	if (ReadBool(ValueName, &value))
	{
		*Value = value;
		return true;
	}

	return false;
}

bool CIGRegistry::WriteBool(CString ValueName, BOOL Value)
{
	LONG RetVal = RegSetValueEx(key[CurPos],ValueName,NULL,REG_DWORD,(BYTE*)&Value,sizeof(int));

	return (RetVal == ERROR_SUCCESS);
}

bool CIGRegistry::ReadStringArray(CString ValueName, CStringArray &Value)
{
	Value.RemoveAll();
	DWORD size = 0;
	RegQueryValueEx(key[CurPos],ValueName,NULL,NULL,NULL,&size);
	if (size == 0)
		return false;

	char *buffer = new char[size];
	LONG RetVal = RegQueryValueEx(key[CurPos],ValueName,NULL,NULL,(BYTE*)buffer,&size);

	if (RetVal == ERROR_SUCCESS)
	{
		char* pos = buffer;
		while (*pos != '\0')
		{
			Value.Add(pos);
			pos += Value[Value.GetUpperBound()].GetLength() + 1;
		}
		delete[] buffer;
		return true;
	}

	if (RetVal == ERROR_FILE_NOT_FOUND)
	{
		OutputDebugString("Error! Couldn't find multistring value '");
		OutputDebugString(ValueName);
		OutputDebugString("'\n");
	}
	delete[] buffer;

	return false;
}

bool CIGRegistry::WriteStringArray(CString ValueName, const CStringArray &Value)
{
	DWORD len = 1;
	for (int i = 0; i < Value.GetCount(); i++)
	{
		// Empty strings can't be stored.
		if (Value[i].IsEmpty())
			return false;
		len += Value[i].GetLength() + 1;
	}
	BYTE* buf = new BYTE[len];
	BYTE* pos = buf;
	for (int i = 0; i < Value.GetCount(); i++)
	{
		memcpy(pos, Value[i].GetString(), Value[i].GetLength() + 1);
		pos += Value[i].GetLength() + 1;
	}
	*pos = '\0';
	LONG RetVal = RegSetValueEx(key[CurPos],ValueName,NULL,REG_MULTI_SZ,buf,len);
	delete[] buf;

	return (RetVal == ERROR_SUCCESS);
}

bool CIGRegistry::KeyExists(CString KeyName)
{
	HKEY subkey = NULL;
	LONG RetVal = RegOpenKeyEx(key[CurPos],KeyName,NULL,KEY_READ,&subkey);
	if (RetVal == ERROR_SUCCESS)
		RegCloseKey(subkey);

	return (RetVal == ERROR_SUCCESS);
}
#endif
