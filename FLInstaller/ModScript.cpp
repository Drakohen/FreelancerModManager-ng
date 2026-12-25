// ModScript.cpp
// 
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

#include "StdAfx.h"
#include "resource.h"
#include "FLModManager.h"
#include "FLModManagerDlg.h"
#include "modscript.h"
#include "XMLParser.h"
#include "Bini.h"
#include "FLS1.h"
#include "Shlwapi.h"
#include "IGRegistry.h"
#include "resdll.h"
#define ANOTHER_TIMER_FILE
#include "MultiTimer.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

CString Error = "Error: ";
CString Warning = "Warning: ";
CString IgnoredError = "Error (ignored): ";

#define LOGERROR(x) return theDlg->Log(Error + x)
#define LOGERRORF(x, ...) return theDlg->Logf(Error + x, __VA_ARGS__)
#define LOGWARNINGF(x, ...) theDlg->Logf(Warning + x, __VA_ARGS__)

static bool sectionWrapped;
static int ErrorCount;
#define ALLOWED_ERRORS 20

#define ANALYZE \
	if (Analyze) \
	{ \
		if (++ErrorCount < ALLOWED_ERRORS) \
			continue; \
		theDlg->Log("Too many errors, stopping analysis."); \
	} \
	return false;

#define MAJOR(x) \
	{ \
		theDlg->Log(Error + x); \
		ANALYZE \
	}

#define MAJORF(x, ...) \
	{ \
		theDlg->Logf(Error + x, __VA_ARGS__); \
		ANALYZE \
	}

#define MINOR(x) \
	{ \
		if (iData.IgnoreErrors) \
		{ \
			if (Analyze) \
				theDlg->Log(IgnoredError + x); \
			continue; \
		} \
		MAJOR(x) \
	}

#define MINORF(x, ...) \
	{ \
		if (iData.IgnoreErrors) \
		{ \
			if (Analyze) \
				theDlg->Logf(IgnoredError + x, __VA_ARGS__); \
			continue; \
		} \
		MAJORF(x, __VA_ARGS__) \
	}

#define CHECKREPEAT \
	if (infinite && k != 1) \
	{ \
		break; \
	}

#define FINDSECTION \
	bNextSectionOnly = (group && k > 1); \
	int searchStart = LineNumber; \
	int SectionEnd = (repeat == 1) ? LineNumber : -1; \
	int SectionBeg = FindSection(Section[l],FileBuffer,LineNumber,SectionEnd); \
	bNextSectionOnly = false; \
	if (SectionBeg < 0) \
	{ \
		CHECKREPEAT \
		MINOR(NotFound(iData.XMLFileName, iData.SectionLineNumber[l], "section", k, Section[l], iData.FileToModify)); \
	} \
	if (Analyze) \
	{ \
		if (sectionWrapped) \
			theDlg->Logf("Wrapped: %s:%u: line(s) within section:", iData.XMLFileName, iData.SectionLineNumber[l]); \
		if (LineNumber < searchStart) \
			theDlg->Logf("Wrapped: %s:%u: found section at %d, started at %d.", iData.XMLFileName, iData.SectionLineNumber[l], LineNumber+1, searchStart+1); \
	} \
	if (l == iData.Next) \
		NextLine = LineNumber;

#define LOGWARNING(x) RetVal = theDlg->Log(Warning + x + (Test ? " (test run)" : ""))

CStringList CModScript::RestoreFiles;
CStringSet CModScript::ExplicitCopy;
CArray<MSData> CModScript::FileData;

bool CModScript::bNextSectionOnly;
bool CModScript::Analyze;

CModScript::CModScript(void)
{
}

CModScript::~CModScript(void)
{
}

bool CModScript::Load(CString SD, CString SDTitle)
{
	CString ScriptLoc;
	Data.SetSize(0,50);
	Activated = false;
	bModifiesRestart = false;
	bModifiesFLIni = false;
	bModifiesResources = false;
	Header.Author.Empty();
	Header.Description.Empty();
	Header.Name.Empty();
	Header.URL.Empty();
	Header.Version = 0;
	Header.SaveSafe = false;
	Header.Exclusive = false;
	Header.ModVersion = 0;
	Header.ModUpdateURL.RemoveAll();

	ScriptDir = SD;
	ScriptDirTitle = SDTitle;
	BackupDir = theDlg->Directory + "flmmbak\\" + SDTitle;

	if (ScriptDir.IsEmpty())
		LOGERROR("invalid script path.");

	ScriptLoc = "script.xml";

	ExplicitCopy.RemoveAll();
	FileData.RemoveAll();

	if (PathFileExists(ScriptLoc))
	{
		theDlg->Log("Parsing mod script...");

		CXMLParser XP;
		if (!XP.Load(ScriptLoc))
			return false;

		theDlg->Log("Reading mod script...");

		if (!XP.FindTag("script"))
			LOGERROR("unable to find 'script' tag in script.");

		if (XP.FindTag("header"))
		{
			if (XP.FindTag("scriptversion",false))
			{
				Header.Version = ToDouble(XP.GetTagDataString());
				if (Header.Version > FLMM_VERSION)
					LOGERRORF("script only works with FLMM v%.2f or newer (this is v%.2f).",Header.Version,FLMM_VERSION);
			}
			else
				LOGERROR("tag 'scriptversion' not found in header.");

			if (XP.FindTag("name",false))
				Header.Name = XP.GetTagDataString();
			else
				LOGERROR("tag 'name' not found in header.");

			if (XP.FindTag("savesafe",false))
				Header.SaveSafe = (XP.GetTagDataString().CompareNoCase("true") == 0);

			if (XP.FindTag("exclusive",false))
				Header.Exclusive = (XP.GetTagDataString().CompareNoCase("true") == 0);

			if (XP.FindTag("author",false))
				Header.Author = XP.GetTagDataString();
			else
				LOGERROR("tag 'author' not found in header.");

			if (XP.FindTag("modurl",false))
				Header.URL = XP.GetTagDataString();

			if (XP.FindTag("modversion",false))
				Header.ModVersion = ToDouble(XP.GetTagDataString());

			if (XP.FindTag("modupdateurl",false))
			{
				CStringArray* SA = XP.GetTagDataArray();
				Header.ModUpdateURL.Copy(*SA);
				delete SA;
			}

			if (XP.FindTag("description",false))
			{
				CStringArray *SA = XP.GetTagDataArray();
				if (!SA->IsEmpty())
				{
					Header.Description = SA->GetAt(0);
					for (int i=1;i<SA->GetCount();i++)
					{
						Header.Description += "\r\n";
						Header.Description += SA->GetAt(i);
					}
				}
				delete SA;
			}
			else
				LOGERROR("tag 'description' not found in header.");

			if (XP.FindTag("options"))
			{
				MSOption Option;
				MSOptionItem Item;
				while (XP.FindTag("option"))
				{
					CString ErrorFileName = XP.GetFileName();
					UINT ErrorLineNumber = XP.GetLineNumber();

					if (XP.FindTag("id",false))
						Option.Id = ToInt(XP.GetTagDataString());
					else if (ModOption.IsEmpty())
						Option.Id = 1;
					else
						Option.Id = ModOption[ModOption.GetUpperBound()].Id+1;
					if (Option.Id >= 0 && FindModOption(Option.Id) >= 0)
						LOGERRORF("%s:%u: option id '%d' already exists.", ErrorFileName, ErrorLineNumber, Option.Id);

					if (XP.FindTag("name",false))
						Option.Name = XP.GetTagDataString();
					else if (Option.Id < 0)
						Option.Name.Empty();
					else
						LOGERRORF("%s:%u: option has no name.", ErrorFileName, ErrorLineNumber);
					
					Option.SaveSafe = (!XP.FindTag("savesafe",false) || XP.GetTagDataString().CompareNoCase("true") == 0);

					while (XP.FindTag("item",false))
					{
						ErrorFileName = XP.GetFileName();
						ErrorLineNumber = XP.GetLineNumber();
						
						CStringArray* SA = XP.GetTagDataArray();
						Item.Value.Copy(*SA);
						delete SA;
						XP.GoDown();

						if (XP.FindTag("value",false))
						{
							if (!Item.Value.IsEmpty())
								LOGWARNINGF("%s:%u: ignoring 'value' attribute.", ErrorFileName, ErrorLineNumber);
							else
								Item.Value.Add(XP.GetTagDataString());
						}
						while (XP.FindTag("source",false))
						{
							MyCStringArray* MSA = (MyCStringArray*)XP.GetTagDataArray();
							Item.Source.Add(*MSA);
							delete MSA;
						}

						if (XP.FindTag("id",false))
							Item.Id = ToInt(XP.GetTagDataString());
						else if (Option.Item.IsEmpty())
							Item.Id = 1;
						else
							Item.Id = Option.Item[Option.Item.GetUpperBound()].Id+1;
						if (FindModOptionItem(Option.Item, Item.Id) >= 0)
							LOGERRORF("%s:%u: item '%d' already exists.", ErrorFileName, ErrorLineNumber, Item.Id);

						if (XP.FindTag("name",false))
							Item.Name = XP.GetTagDataString();
						else
							LOGERRORF("%s:%u: item has no name.", ErrorFileName, ErrorLineNumber);
						
						Option.Item.Add(Item);
						XP.GoUp();
					}
					if (Option.Id < 0)
					{
						// Negative id means a label.  If there's no items, create a blank one.
						if (Option.Item.IsEmpty())
						{
							Item.Name.Empty();
							Item.Id = 0;
							Option.Item.Add(Item);
						}
						else if (Option.Item.GetCount() > 1)
							LOGWARNINGF("%s:%u: option labels can only have one item.", ErrorFileName, ErrorLineNumber);
					}
					else if (Option.Item.IsEmpty())
					{
						// Create a boolean option, via a checkbox (the blank name flags it).
						int checked = (XP.FindTag("checked",false) && XP.GetTagDataString().CompareNoCase("true") == 0);
						Item.Name.Empty();
						Item.Id = checked;
						Option.Item.Add(Item);
						Item.Id = !checked;
						Option.Item.Add(Item);
					}

					ModOption.Add(Option);
					Option.Item.RemoveAll();
					XP.GoUp();
				}

				XP.GoUp();
			}

			XP.GoUp();
		}

		while (XP.FindTag("stringdata",false))
		{
			CString ErrorFileName = XP.GetFileName();
			UINT ErrorLineNumber = XP.GetLineNumber();

			CString tmpName, tmpData;

			tmpData = XP.GetTagDataString();
			XP.GoDown();

			if (XP.FindTag("name",false))
				tmpName = XP.GetTagDataString();
			else
				LOGERRORF("%s:%u: stringdata has no name.", ErrorFileName, ErrorLineNumber);

			if (XP.FindTag("data",false))
				tmpData = XP.GetTagDataString();
			
			if (tmpData.IsEmpty())
				LOGERRORF("%s:%u: stringdata '%s' has no data.", ErrorFileName, ErrorLineNumber, tmpName);

			ResourceDataStr[tmpName.MakeLower()] = tmpData;
			XP.GoUp();
		}

		while (XP.FindTag("xmldata",false))
		{
			CString ErrorFileName = XP.GetFileName();
			UINT ErrorLineNumber = XP.GetLineNumber();

			CString tmpName, tmpData;

			tmpData = XP.GetTagDataString();
			XP.GoDown();

			if (XP.FindTag("name",false))
				tmpName = XP.GetTagDataString();
			else
				LOGERRORF("%s:%u: xmldata has no name.", ErrorFileName, ErrorLineNumber);

			if (XP.FindTag("data",false))
				tmpData = XP.GetTagDataString();
			
			if (tmpData.IsEmpty())
				LOGERRORF("%s:%u: xmldata '%s' has no data.", ErrorFileName, ErrorLineNumber, tmpName);

			ResourceDataXml[tmpName.MakeLower()] = tmpData;
			XP.GoUp();
		}

		CString prevDataFile;
		int prevMethod = -1;
		CArray<MSDataOption> prevOptions, defaultOptions;
		bool foundOption = false, prevNotOption = false, defaultNotOption = false;
		while (true)
		{
			while (XP.FindTag("data"))
			{
				CString ErrorFileName = XP.GetFileName();
				UINT ErrorLineNumber = XP.GetLineNumber();

				MSData TmpData;
				TmpData.XMLFileName = ErrorFileName;
				TmpData.DataLineNumber = ErrorLineNumber;

				if (XP.FindTag("file",false))
					prevDataFile = ConvertSlashes(XP.GetTagDataString());
				else if (prevDataFile.IsEmpty())
					LOGERRORF("%s:%u: data has no file.", ErrorFileName, ErrorLineNumber);
				if (!AddFileToModify(TmpData, prevDataFile))
					return false;

				if (XP.FindTag("method",false))
				{
					CString tmp = XP.GetTagDataString().MakeLower();
					if (tmp == "copyfile")
						prevMethod = COPYFILE;
					else if (tmp == "renamefile")
						prevMethod = RENAMEFILE;
					else if (tmp == "append" || tmp == "fileappend")
						prevMethod = FILEAPPEND;
					else if (tmp == "replace" || tmp == "filereplace")
						prevMethod = FILEREPLACE;
					else if (tmp == "transform" || tmp == "filetransform")
						prevMethod = FILETRANSFORM;
					else if (tmp == "insert" || tmp == "fileinsert")
						prevMethod = FILEINSERT;
					else if (tmp == "sectionappend")
						prevMethod = SECTIONAPPEND;
					else if (tmp == "sectionreplace")
						prevMethod = SECTIONREPLACE;
					else if (tmp == "multisectionreplace")
						prevMethod = MULTISECTIONREPLACE;
					else if (tmp == "sectiontransform")
						prevMethod = SECTIONTRANSFORM;
					else if (tmp == "sectioninsert")
						prevMethod = SECTIONINSERT;
					else if (tmp == "sectiondelete")
						prevMethod = SECTIONDELETE;
					else if (tmp == "sectionmodify")
						prevMethod = SECTIONMODIFY;
					else if (tmp == "hexedit")
						prevMethod = HEXEDIT;
					else
						LOGERRORF("%s:%u: unknown method '%s'.", ErrorFileName, ErrorLineNumber, tmp);
				}
				else if (prevMethod < 0)
					LOGERRORF("%s:%u: data has no method.", ErrorFileName, ErrorLineNumber);
				TmpData.MethodType = prevMethod;

				if (TmpData.MethodType != COPYFILE && TmpData.subType == MSData::SubType::Cache)
					LOGERRORF("%s:%u: only the copyfile method is allowed on files that reside in the cache directory.", ErrorFileName, ErrorLineNumber);

				if (XP.FindTag("options",false))
				{
					MSDataOption DataOption;
					CString Options = XP.GetTagDataString();
					if (Options == "^")
					{
						if (prevOptions.IsEmpty())
							LOGERRORF("%s:%u: previous <data> tag had no options.", ErrorFileName, ErrorLineNumber);
						TmpData.OptionArray.Copy(prevOptions);
						TmpData.NotOption = prevNotOption;
					}
					else
					{
						int curPos = 0;
						if (Options[0] == '!')
						{
							TmpData.NotOption = true;
							curPos++;
						}
						CString token = Options.Tokenize(",",curPos);
						while (!token.IsEmpty())
						{
							int sep = token.Find(':');
							if (sep == 0)
								LOGERRORF("%s:%u: option '%s' has no option id.", ErrorFileName, ErrorLineNumber, token);
							if (sep < 0)
								LOGERRORF("%s:%u: option '%s' has no item id.", ErrorFileName, ErrorLineNumber, token);
							DataOption.OptionId = ToInt(token);
							int index = FindModOption(DataOption.OptionId);
							if (index < 0)
								LOGERRORF("%s:%u: option id '%d' not found.", ErrorFileName, ErrorLineNumber, DataOption.OptionId);
							DataOption.ItemId = atoi(token.GetString() + sep + 1);
							if (FindModOptionItem(ModOption[index].Item, DataOption.ItemId) < 0)
								LOGERRORF("%s:%u: option item '%d:%d' not found.", ErrorFileName, ErrorLineNumber, DataOption.OptionId, DataOption.ItemId);
							TmpData.OptionArray.Add(DataOption);

							token = Options.Tokenize(",",curPos);
						}
						prevOptions.Copy(TmpData.OptionArray);
						prevNotOption = TmpData.NotOption;
					}
				}
				else 
				{
					prevOptions.RemoveAll();
					TmpData.OptionArray.Copy(defaultOptions);
					TmpData.NotOption = defaultNotOption;
				}

				if (XP.FindTag("ignoreErrors",false))
					TmpData.IgnoreErrors = (XP.GetTagDataString().CompareNoCase("true") == 0);

				if (XP.FindTag("newFile",false))
					TmpData.newFile = (XP.GetTagDataString().CompareNoCase("true") == 0);

				if (XP.FindTag("numTimes",false))
				{
					CString times = XP.GetTagDataString().MakeLower();
					if (times == "all")
						TmpData.numTimes = -1;
					else if (times == "group")
						TmpData.numTimes = -2;
					else
						TmpData.numTimes = ToInt(times);
				}

				if (XP.FindTag("start",false))
				{
					TmpData.StartLine = ToInt(XP.GetTagDataString());
					if (TmpData.StartLine < 0)
					{
						TmpData.StartLine = 0;
						LOGWARNINGF("%s:%u: ignoring start", ErrorFileName, ErrorLineNumber);
					}
				}

				MyCStringArray *MSA;

				XP.GoUp();
				MSA = (MyCStringArray*)XP.GetTagDataArray();
				XP.GoDown();
				bool blank_data = true;
				for (int i = 0; i < MSA->GetCount(); i++)
				{
					// People use semicolon for XML comments, too.
					if (!((*MSA)[i].IsEmpty() || (*MSA)[i][0] == ';'))
					{
						blank_data = false;
						break;
					}
				}
				if (!blank_data)
				{
					if (TmpData.MethodType == FILEAPPEND || TmpData.MethodType == HEXEDIT)
					{
						TmpData.Source.Add(*MSA);
						blank_data = true;
					}
					else if (TmpData.MethodType < SectionMethod)
					{
						MyCStringArray dst, src;
						MyCStringArray* msa = &dst;
						int dst_line = 0;
						for (int i = 0;; i++)
						{
							if (i == MSA->GetCount() || (*MSA)[i].IsEmpty())
							{
								if (msa == &dst)
									LOGERRORF("%s:%u: missing dest/source lines.", ErrorFileName, ErrorLineNumber+1+dst_line);
								TmpData.Source.Add(src);
								TmpData.Dest.Add(dst);
								TmpData.DestLineNumber.Add(ErrorLineNumber+1+dst_line);

								if (i == MSA->GetCount())
									break;

								src.RemoveAll();
								dst.RemoveAll();
								msa = &dst;
							}
							else if ((*MSA)[i][0] == '-')
							{
								if (msa == &src)
									LOGERRORF("%s:%u: unexpected separator.", ErrorFileName, ErrorLineNumber+1+i);
								msa = &src;
							}
							else
								msa->Add((*MSA)[i]);
						}
						blank_data = true;
					}
				}
				if (blank_data)
					delete MSA;

				while (!blank_data || XP.FindTag("section",false))
				{
					UINT sectionLine;
					CString header, key, value;
					
					if (!blank_data)
					{
						sectionLine = ErrorLineNumber;
						blank_data = true;
					}
					else
					{
						sectionLine = XP.GetLineNumber();

						MSA = (MyCStringArray*)XP.GetTagDataArray();
						if (MSA->IsEmpty())
						{
							delete MSA;
							LOGERRORF("%s:%u: empty section.", ErrorFileName, sectionLine);
						}

						XP.GoDown();
						if (XP.FindTag("header",false))
						{
							header = XP.GetTagDataString();
							if (header[0] != '[')
							{
								header.Insert(0, '[');
								header += ']';
							}
							MSA->InsertAt(0, header);
						}
						if (XP.FindTag("key",false))
							key = XP.GetTagDataString();
						if (!key.IsEmpty() && header.IsEmpty())
							LOGERRORF("%s:%u: key must be used in conjuction with header.", ErrorFileName, sectionLine);
						if (XP.FindTag("value",false))
							value = XP.GetTagDataString();
						if (!value.IsEmpty() && header.IsEmpty())
							LOGERRORF("%s:%u: value must be used in conjuction with header.", ErrorFileName, sectionLine);
						XP.GoUp();
					}

					if ((*MSA)[0][0] != '[')
					{
						CString line = (*MSA)[0];
						delete MSA;
						LOGERRORF("%s:%u: first line of section ('%s') doesn't start with '['.", ErrorFileName, sectionLine, line);
					}
					if ((*MSA)[0].CompareNoCase("[resources]") == 0 && prevDataFile.CompareNoCase("exe\\freelancer.ini") == 0)
						bModifiesResources = true;

					if (TmpData.MethodType != MULTISECTIONREPLACE)
					{
						if (header.IsEmpty())
						{
							bool has_dest = (TmpData.MethodType >= SectionMethodUsesDest);
							bool inline_section = false;
							MyCStringArray sec, dst, src;
							MyCStringArray* msa = &sec;
							sec.Add((*MSA)[0]);
							int sec_line = 0, dst_line;
							for (int i = 1;; i++)
							{
								if (i == MSA->GetCount() || (*MSA)[i][0] == '[')
								{
									TmpData.Section.Add(sec);
									TmpData.SectionLineNumber.Add(sectionLine+1+sec_line);

									if (i == MSA->GetCount() && !inline_section)
										break;

									if (has_dest)
									{
										if (msa == &sec)
											LOGERRORF("%s:%u: missing dest lines.", ErrorFileName, sectionLine+1+sec_line);
										TmpData.Dest.Add(dst);
										TmpData.DestLineNumber.Add(sectionLine+1+dst_line);
									}
									
									if (TmpData.MethodType != SECTIONDELETE)
									{
										if (msa != &src)
											LOGERRORF("%s:%u: missing source lines.", ErrorFileName, sectionLine+1+sec_line);
										TmpData.Source.Add(src);
									}

									if (i == MSA->GetCount())
										break;

									src.RemoveAll();
									dst.RemoveAll();
									sec.RemoveAll();
									sec.Add((*MSA)[i]);
									sec_line = i;
									msa = &sec;
								}
								else if ((*MSA)[i][0] == '-')
								{
									if (msa == &src || TmpData.MethodType == SECTIONDELETE)
										LOGERRORF("%s:%u: unexpected separator.", ErrorFileName, sectionLine+1+i);
									msa = (msa == &sec && has_dest) ? dst_line = i+1, &dst : &src;
									inline_section = true;
								}
								else if (!(*MSA)[i].IsEmpty())
									msa->Add((*MSA)[i]);
							}
						}
						else
						{
							MyCStringArray sec, src;
							sec.Add(header);
							sec.Add("");
							src.Add("");
							bool first_value = true;
							int first_line = 0;
							for (int i = 1; i < MSA->GetCount(); i++)
							{
								sec[1] = (*MSA)[i];
								if (sec[1].IsEmpty())
									continue;
								if (first_line == 0)
									first_line = i;
								int pos = sec[1].Find("::");
								if (pos < 0)
								{
									if (!key.IsEmpty())
										sec[1].Insert(0, key + " = ");
									TmpData.Section.Add(sec);
									TmpData.SectionLineNumber.Add(sectionLine+i);
								}
								else if (pos > 0)
								{
									if (first_value)
									{
										if (i != first_line)
											LOGERRORF("%s:%u: every key must have a value, or none.", ErrorFileName, sectionLine);
										first_value = false;
									}
									src.RemoveAll();
									int src_cnt = 1;
									CString val;
									while (true)
									{
										val = sec[1].Mid(pos+2).TrimLeft();

										sec[1].Truncate(pos);
										sec[1].TrimRight();
										if (!key.IsEmpty())
											sec[1].Insert(0, key + " = ");
										TmpData.Section.Add(sec);
										TmpData.SectionLineNumber.Add(sectionLine+i);

										if (!val.IsEmpty())
											break;

										i++;
										val = (i < MSA->GetCount()) ? (*MSA)[i] : "";
										if (val.IsEmpty())
											LOGERRORF("%s:%u: missing value.", ErrorFileName, sectionLine+i);
										pos = val.Find("::");
										if (pos <= 0)
											break;

										sec[1] = val;
										src_cnt++;
									}
									while (true)
									{
										if (!value.IsEmpty())
											val.Insert(0, value + " = ");
										src.Add(val);
										val = (i+1 < MSA->GetCount()) ? (*MSA)[i+1] : "";
										if (val.IsEmpty() || val.Find("::") >= 0)
											break;
										i++;
									};
									while (src_cnt-- != 0)
										TmpData.Source.Add(src);
								}
								else // (pos == 0)
								{
									LOGERRORF("%s:%u: missing key.", ErrorFileName, sectionLine+i);
								}
							}
						}
					}
					else
					{
						MyCStringArray from_sec, upto_sec;
						if (!header.IsEmpty())
						{
							upto_sec.Add(header);
							from_sec.Add(header);
							from_sec.Add("");
							for (int i = 1; i < MSA->GetCount(); i++)
							{
								from_sec[1] = (*MSA)[i];
								if (from_sec[1].IsEmpty())
									continue;
								if (!key.IsEmpty())
									from_sec[1].Insert(0, key + " = ");
								TmpData.Section.Add(from_sec);
								TmpData.Section.Add(upto_sec);
								TmpData.SectionLineNumber.Add(sectionLine+1+i);
								TmpData.SectionLineNumber.Add(sectionLine+1+i);
							}
						}
						else
						{
							from_sec.Add((*MSA)[0]);
							int from_line = 0, upto_line;
							MyCStringArray* msa = &from_sec;
							for (int i = 1;; i++)
							{
								if (i == MSA->GetCount() || (*MSA)[i][0] == '[')
								{
									if (msa == &from_sec)
									{
										upto_sec.Add(from_sec[0]);
										upto_line = from_line;
									}
									TmpData.Section.Add(from_sec);
									TmpData.Section.Add(upto_sec);
									TmpData.SectionLineNumber.Add(sectionLine+1+from_line);
									TmpData.SectionLineNumber.Add(sectionLine+1+upto_line);

									if (i == MSA->GetCount())
										break;

									upto_sec.RemoveAll();
									from_sec.RemoveAll();
									from_sec.Add((*MSA)[i]);
									from_line = i;
									msa = &from_sec;
								}
								else if ((*MSA)[i][0] == '-')
								{
									if (msa == &upto_sec)
										LOGERRORF("%s:%u: unexpected section separator.", ErrorFileName, sectionLine+1+i);
									if (i == MSA->GetUpperBound() || (*MSA)[i+1][0] != '[')
										LOGERRORF("%s:%u: expecting section header.", ErrorFileName, sectionLine+1+i+1);
									
									upto_sec.Add((*MSA)[++i]);
									upto_line = i;
									msa = &upto_sec;
								}
								else if (!(*MSA)[i].IsEmpty())
									msa->Add((*MSA)[i]);
							}
						}
					}
					delete MSA;
				}

				while (XP.FindTag("dest",false))
				{
					MSA = (MyCStringArray*)XP.GetTagDataArray();
					if (MSA->IsEmpty() && TmpData.MethodType != SECTIONINSERT && TmpData.MethodType != FILEINSERT)
					{
						delete MSA;
						LOGERRORF("%s:%u: dest is empty.", XP.GetFileName(), XP.GetLineNumber());
					}
					TmpData.Dest.Add(*MSA);
					TmpData.DestLineNumber.Add(XP.GetLineNumber());
					delete MSA;
				}

				while (XP.FindTag("source",false))
				{
					MSA = (MyCStringArray*)XP.GetTagDataArray();
					TmpData.Source.Add(*MSA);
					delete MSA;
				}
				if (TmpData.ScanFile != MSData::ScanType::Both)
				{
					for (int i = 0; i < TmpData.Source.GetCount(); i++)
					{
						for (int j = 0; j < TmpData.Source[i].GetCount(); j++)
						{
							if (!(TmpData.ScanFile & MSData::ScanType::Resource) &&
								TmpData.Source[i][j].Find("GENERATE") >= 0)
							{
								TmpData.ScanFile |= MSData::ScanType::Resource;
								if (TmpData.ScanFile == MSData::ScanType::Both)
									goto break2;
							}
							if (!(TmpData.ScanFile & MSData::ScanType::Option) &&
								TmpData.Source[i][j].Find("OPTION") >= 0)
							{
								TmpData.ScanFile |= MSData::ScanType::Option;
								if (TmpData.ScanFile == MSData::ScanType::Both)
									goto break2;
							}
						}
					}
					break2: ;
				}

				if (XP.FindTag("next",false))
				{
					TmpData.Next = ToInt(XP.GetTagDataString());
					if (TmpData.Next != 0)
					{
						int count;
						if (TmpData.MethodType == FILEREPLACE || TmpData.MethodType == FILEINSERT)
							count = TmpData.Dest.GetCount();
						else if (TmpData.MethodType == FILETRANSFORM)
							count = TmpData.Dest[0].GetCount();
						else
							count = TmpData.Section.GetCount();
						if (TmpData.Next < 0)
							TmpData.Next += count + 1;
						if (TmpData.Next <= 0 || TmpData.Next > count)
							LOGERRORF("%s:%u: next (%d) must be between 1 and %d.", ErrorFileName, ErrorLineNumber, TmpData.Next, count);
					}
				}
				TmpData.Next--;
				
				int source_cnt = TmpData.Source.GetCount();
				int section_cnt = TmpData.Section.GetCount();
				int dest_cnt = TmpData.Dest.GetCount();

				switch(TmpData.MethodType)
				{
				case FILEAPPEND:
					if (source_cnt != 1)
						LOGERRORF("%s:%u: fileappend should have one source tag.", ErrorFileName, ErrorLineNumber);
					if (TmpData.numTimes != 1)
						LOGWARNINGF("%s:%u: ignoring numTimes.", ErrorFileName, ErrorLineNumber);
					if (dest_cnt != 0)
						LOGWARNINGF("%s:%u: ignoring dest tags.", ErrorFileName, ErrorLineNumber);
					break;
					
				case SECTIONAPPEND:
					if (section_cnt == 0)
						LOGERRORF("%s:%u: sectionappend is missing section tags.", ErrorFileName, ErrorLineNumber);
					if (source_cnt == 0)
						LOGERRORF("%s:%u: sectionappend is missing source tags.", ErrorFileName, ErrorLineNumber);
					if (source_cnt > section_cnt)
						LOGERRORF("%s:%u: more source tags (%d) than section tags (%d).", ErrorFileName, ErrorLineNumber, source_cnt, section_cnt);
					if (dest_cnt != 0)
						LOGWARNINGF("%s:%u: ignoring dest tags.", ErrorFileName, ErrorLineNumber);
					break;

				case SECTIONREPLACE:
					if (section_cnt == 0)
						LOGERRORF("%s:%u: sectionreplace is missing section tags.", ErrorFileName, ErrorLineNumber);
					if (dest_cnt == 0)
					{
						if (source_cnt == 0)
							LOGERRORF("%s:%u: sectionreplace is missing dest and source tags.", ErrorFileName, ErrorLineNumber);
						if (section_cnt != source_cnt)
							LOGERRORF("%s:%u: source tags (%d) do not match section tags (%d).", ErrorFileName, ErrorLineNumber, source_cnt, section_cnt);
						if (TmpData.numTimes != 1)
							LOGWARNINGF("%s:%u: ignoring numTimes.", ErrorFileName, ErrorLineNumber);
					}
					else if (source_cnt == 0)
					{
						if (dest_cnt != section_cnt && dest_cnt != 1)
							LOGERRORF("%s:%u: dest tags (%d) do not match section tags (%d).", ErrorFileName, ErrorLineNumber, dest_cnt, section_cnt);
					}
					else if (source_cnt == 1 && dest_cnt != 1)
					{
						if (dest_cnt != section_cnt && section_cnt != 1)
							LOGERRORF("%s:%u: dest tags (%d) do not match section tags (%d).", ErrorFileName, ErrorLineNumber, dest_cnt, section_cnt);
					}
					else
					{
						if (dest_cnt != source_cnt)
							LOGERRORF("%s:%u: dest tags (%d) do not match source tags (%d).", ErrorFileName, ErrorLineNumber, dest_cnt, source_cnt);
						if (section_cnt > 1 && dest_cnt > section_cnt)
							LOGERRORF("%s:%u: more dest tags (%d) than section tags (%d).", ErrorFileName, ErrorLineNumber, dest_cnt, section_cnt);
					}
					break;

				case MULTISECTIONREPLACE:
					if (section_cnt == 0)
						LOGERRORF("%s:%u: multisectionreplace is missing section tags.", ErrorFileName, ErrorLineNumber);
					if (source_cnt != 0 && source_cnt != section_cnt)
						LOGERRORF("%s:%u: source tags (%d) do not match section tags (%d).", ErrorFileName, ErrorLineNumber, source_cnt, section_cnt);
					if (dest_cnt != 0)
						LOGWARNINGF("%s:%u: ignoring dest tags.", ErrorFileName, ErrorLineNumber);
					if (TmpData.numTimes != 1)
						LOGWARNINGF("%s:%u: ignoring numTimes.", ErrorFileName, ErrorLineNumber);
					break;

				case SECTIONTRANSFORM:
					if (section_cnt == 0)
						LOGERRORF("%s:%u: sectiontransform is missing section tags.", ErrorFileName, ErrorLineNumber);
					if (dest_cnt > section_cnt)
						LOGERRORF("%s:%u: more dest tags (%d) than section tags (%d).", ErrorFileName, ErrorLineNumber, dest_cnt, section_cnt);
					if (dest_cnt != source_cnt)
						LOGERRORF("%s:%u: dest tags (%d) do not match source tags (%d).", ErrorFileName, ErrorLineNumber, dest_cnt, source_cnt);
					for (int i = 0; i < dest_cnt; i++)
						if (TmpData.Dest[i].GetCount() != TmpData.Source[i].GetCount())
					 		LOGERRORF("%s:%u: dest lines (%d) do not match source lines (%d).", ErrorFileName, TmpData.DestLineNumber[i], TmpData.Dest[i].GetCount(), TmpData.Source[i].GetCount());
					break;

				case SECTIONINSERT:
					if (section_cnt == 0)
						LOGERRORF("%s:%u: sectioninsert is missing section tags.", ErrorFileName, ErrorLineNumber);
					if (source_cnt == 0)
						LOGERRORF("%s:%u: sectioninsert is missing source tags.", ErrorFileName, ErrorLineNumber);
					if (source_cnt > section_cnt && section_cnt != 1)
						LOGERRORF("%s:%u: more source tags (%d) than section tags (%d).", ErrorFileName, ErrorLineNumber, source_cnt, section_cnt);
					if (dest_cnt != 0 && dest_cnt != source_cnt)
						LOGERRORF("%s:%u: dest tags (%d) do not match source tags (%d).", ErrorFileName, ErrorLineNumber, dest_cnt, source_cnt);
		
					if (XP.FindTag("after",false) && XP.GetTagDataString().CompareNoCase("true") == 0)
						TmpData.InsertAfter = true;
					break;

				case COPYFILE:
					if (XP.FindTag("sourcefile",false))
						TmpData.FileToCopy = ScriptDir + "\\" + ConvertSlashes(XP.GetTagDataString());
					else
					{
						CString file = ConvertSlashes(TmpData.FileToModify);
						int path = file.ReverseFind('\\');
						if (path >= 0)
							file = file.Mid(path+1);
						TmpData.FileToCopy = ScriptDir + "\\Options\\" + file;
					}
					ExplicitCopy.Add(TmpData.FileToCopy);
					
					if (XP.FindTag("scanfile",false))
					{
						CString scan = XP.GetTagDataString().MakeLower();
						TmpData.ScanFile = (scan == "true")		 ? MSData::ScanType::Both :
										   (scan == "resources") ? MSData::ScanType::Resource :
										   (scan == "options")	 ? MSData::ScanType::Option :
																   0;
					}
					break;

				case RENAMEFILE:
					if (XP.FindTag("newfilename",false))
						TmpData.FileToCopy = theDlg->Directory + ConvertSlashes(XP.GetTagDataString());
					break;

				case SECTIONDELETE:
					if (section_cnt == 0)
						LOGERRORF("%s:%u: sectiondelete is missing section tags.", ErrorFileName, ErrorLineNumber);
					break;

				case FILEREPLACE:
					if (dest_cnt == 0)
						LOGERRORF("%s:%u: filereplace has no dest tags.", ErrorFileName, ErrorLineNumber);
					if (dest_cnt != source_cnt && source_cnt > 1)
						LOGERRORF("%s:%u: dest tags (%d) do not match source tags (%d).", ErrorFileName, ErrorLineNumber, dest_cnt, source_cnt);
					break;

				case FILETRANSFORM:
					if (dest_cnt != 1)
						LOGERRORF("%s:%u: filetransform should only have one dest tag.", ErrorFileName, ErrorLineNumber);
					if (source_cnt != 1)
						LOGERRORF("%s:%u: filetransform should only have one source tag.", ErrorFileName, ErrorLineNumber);
					if (TmpData.Dest[0].GetCount() != TmpData.Source[0].GetCount())
						LOGERRORF("%s:%u: dest lines (%d) do not match source lines (%d).", ErrorFileName, ErrorLineNumber, TmpData.Dest[0].GetCount(), TmpData.Source[0].GetCount());
					break;

				case FILEINSERT:
					if (source_cnt == 0)
						LOGERRORF("%s:u: fileinsert is missing source tags.", ErrorFileName, ErrorLineNumber);
					if (dest_cnt != 0 && dest_cnt != source_cnt)
						LOGERRORF("%s:%u: dest tags (%d) do not match source tags (%d).", ErrorFileName, ErrorLineNumber, dest_cnt, source_cnt);
					break;

				case SECTIONMODIFY:
					if (section_cnt == 0)
						LOGERRORF("%s:%u: sectionmodify is missing section tags.", ErrorFileName, ErrorLineNumber);
					if (source_cnt == 0)
						LOGERRORF("%s:%u: sectionmodify is missing source tags.", ErrorFileName, ErrorLineNumber);
					if (source_cnt > section_cnt)
						LOGERRORF("%s:%u: more source tags (%d) than section tags (%d).", ErrorFileName, ErrorLineNumber, source_cnt, section_cnt);

					for (int i = 0; i < TmpData.Source.GetCount(); i++)
					{
						int badline = SplitKeyValue(TmpData.Source[i]);
						if (badline >= 0)
							LOGERRORF("%s:%u: '%s' has no key.", ErrorFileName, ErrorLineNumber, TmpData.Source[i][badline]);
					}
					break;

				case HEXEDIT:
					if (source_cnt != 1)
						LOGERRORF("%s:%u: hexedit should only have one source tag.", ErrorFileName, ErrorLineNumber);
					break;
				}

				int j = Data.GetCount();
				if (TmpData.FileToModify.CompareNoCase(theDlg->FLIni) == 0)
					j = 0;
				else if (TmpData.MethodType != COPYFILE && TmpData.MethodType != RENAMEFILE)
				{
					for (int k = j; --k >= 0;)
					{
						if (Data[k].FileToModify.CompareNoCase(TmpData.FileToModify) == 0)
						{
							j = k + 1;
							break;
						}
					}
				}
				Data.InsertAt(j, TmpData);

				XP.GoUp();
			}
			if (foundOption)
			{
				XP.GoUp();
				defaultOptions.RemoveAll();
				defaultNotOption = false;
			}
			if (XP.FindTag("option"))
			{
				CString ErrorFileName = XP.GetFileName();
				UINT ErrorLineNumber = XP.GetLineNumber();

				foundOption = true;
				if (XP.FindTag("items",false))
				{
					ErrorFileName = XP.GetFileName();
					ErrorLineNumber = XP.GetLineNumber();

					MSDataOption DataOption;
					CString Options = XP.GetTagDataString();
					int curPos = 0;
					defaultNotOption = (Options[0] == '!');
					if (defaultNotOption)
						curPos++;
					CString token = Options.Tokenize(",",curPos);
					while (!token.IsEmpty())
					{
						int sep = token.Find(':');
						if (sep == 0)
							LOGERRORF("%s:%u: option '%s' has no option id.", ErrorFileName, ErrorLineNumber, token);
						if (sep < 0)
							LOGERRORF("%s:%u: option '%s' has no item id.", ErrorFileName, ErrorLineNumber, token);
						DataOption.OptionId = ToInt(token);
						int index = FindModOption(DataOption.OptionId);
						if (index < 0)
							LOGERRORF("%s:%u: option id '%d' not found.", ErrorFileName, ErrorLineNumber, DataOption.OptionId);
						DataOption.ItemId = atoi(token.GetString() + sep + 1);
						if (FindModOptionItem(ModOption[index].Item, DataOption.ItemId) < 0)
							LOGERRORF("%s:%u: option item '%d:%d' not found.", ErrorFileName, ErrorLineNumber, DataOption.OptionId, DataOption.ItemId);
						defaultOptions.Add(DataOption);

						token = Options.Tokenize(",",curPos);
					}
				}
				else
				{
					LOGERRORF("%s:%u: option has no items.", ErrorFileName, ErrorLineNumber);
				}
			}
			else
				break;
		}
	}

	// Add DLLs in the root mod folder to EXE and [Resources] in freelancer.ini.
	// Adds resources in alphabetical order, so name your files accordingly.
	CFileFind finder;
	CStringArray DllName;
	BOOL bWorking = finder.FindFile("*.dll");
	while (bWorking)
	{
		bWorking = finder.FindNextFile();
		if (!finder.IsHidden())
			DllName.Add(finder.GetFileName());
	}
	finder.Close();
	if (!DllName.IsEmpty())
	{
		SortStringArray(DllName);

		MSData TmpData;
		TmpData.MethodType = COPYFILE;
		MyCStringArray MSA;
		for (int i = 0; i < DllName.GetCount(); i++)
		{
			TmpData.FileToCopy = ScriptDir + "\\" + DllName[i];
			TmpData.FileToModify = theDlg->ExeDir + DllName[i];
			Data.Add(TmpData);

			MSA.Add("DLL = " + DllName[i] + " ;added by FLMM. DO NOT EDIT");
		}
		TmpData.MethodType = SECTIONAPPEND;
		TmpData.FileToModify = theDlg->FLIni;
		TmpData.Source.Add(MSA);
		MSA.RemoveAll();
		MSA.Add("[Resources]");
		TmpData.Section.Add(MSA);
		Data.InsertAt(0,TmpData);

		bModifiesFLIni = true;
		// [Resources] is modified indirectly, so bModifiesResources isn't set here.
	}

	bFoundBak = false;
	if (!FindModFiles(true))
		LOGERROR("problem while searching mod directory for files.");
	if (bFoundBak)
		theDlg->Log(Warning + "mods should not contain files that end in .flmmbak (to fix, remove all the *.flmmbak files from this mod's directory).");
	Data.InsertAt(0, &FileData);
	ExplicitCopy.RemoveAll();
	FileData.RemoveAll();

	if (Header.Name.IsEmpty())
	{
		int pos = ScriptDir.ReverseFind('\\');
		if (pos >= 0)
		{
			Header.Name = ScriptDir.Mid(pos+1);
		}
	}

	if (Data.IsEmpty())
	{
		CString msg = "this mod is empty";
		if (!PathFileExists(ScriptLoc))
			msg += " and doesn't have a script.xml file";
		msg += "; activating it would do nothing!";
		LOGERROR(msg);
	}

	bool Legal = false;
	CString tmp;
	for (int i=0;i<Data.GetCount();i++)
	{
		if (Data[i].FileToModify.IsEmpty())
			continue;
		
		if (Data[i].subType == MSData::SubType::Restart || Data[i].subType == MSData::SubType::SaveGame)
		{
			Legal = true;
			break;
		}

		tmp = Data[i].FileToModify.Mid(theDlg->Directory.GetLength(), 5).MakeLower();
		if (tmp == "data\\" || tmp == "dlls\\" || tmp.Left(4) == "exe\\")
		{
			Legal = true;
			break;
		}
	}
	if (!Legal)
	{
		LOGERROR("This mod (" + Header.Name + ") doesn't contain any files under the DATA, DLLS or EXE folders, "
			+ "so it wouldn't modify anything!\r\nCheck the folder structure for this mod.");
	}

	CheckForSkips(true);

	ResDLLFileName.Empty();
	CIGRegistry userReg(HKEY_CURRENT_USER, "Software", false);
	CIGRegistry legacyReg(HKEY_LOCAL_MACHINE, "Software", false);
	CString data;
	bool userActivated = userReg.DownLevel("Freelancer Mod Manager\\Activated") &&
		userReg.ReadString(ScriptDirTitle, data);
	bool legacyActivated = false;
	if (!userActivated && legacyReg.DownLevel("Freelancer Mod Manager\\Activated"))
		legacyActivated = legacyReg.ReadString(ScriptDirTitle, data);
	if (!userActivated && !legacyActivated)
	{
		Activated = false;
	}
	else
	{
		Activated = true;
		int resLoc = data.Find('-');
		if (resLoc >= 0)
		{
			ResDLLFileName = data.Mid(resLoc+1);
			data.Truncate(resLoc);
		}

		int optionId, itemId, curPos = 0;
		CString token = data.Tokenize(",",curPos);
		while (!token.IsEmpty())
		{
			optionId = ToInt(token);
			int sep = token.Find(':');
			if (sep <= 0)
				break;
			itemId = atoi(token.GetString() + sep + 1);
			int index = FindModOption(optionId);
			if (index < 0)
				LOGWARNINGF("activated option id '%d' no longer exists.", optionId);
			else if (FindModOptionItem(ModOption[index].Item, itemId) < 0)
				LOGWARNINGF("activated option '%d:%d' no longer exists.", optionId, itemId);
			else
				ModOption[index].selectedItem = itemId;

			token = data.Tokenize(",",curPos);
		}
	}

	CheckForSkips(false);

	ReadmeLoc = ScriptDir + "\\readme.txt";
	if (!PathFileExists(ReadmeLoc))
	{
		ReadmeLoc = ScriptDir + "\\readme.html";
		if (!PathFileExists(ReadmeLoc))
			ReadmeLoc.Empty();
	}
	
	return true;
}

bool CModScript::Activate(bool Test)
{
	TIME_SCOPE((Test) ? "Activate (test)" : "Activate")

	clock_t begin_clock = clock();

	CWaitCursor wc;
	CStdioFile myFile;
	CFileException fileException;
	CStringArray FileBuffer;
	StringResourceDll ResDLL;
	CMapStringToString CopyLoc;
	bool Sequential = false, Skip = false;
	int LineNumber = 0;
	BYTE ScanFile = 0;

	ErrorCount = 0;

	for (int i=0;i<Data.GetCount();i++)
	{
		if (i > 0)
			theDlg->ProgressCtrl.StepIt();

		MSData& iData = Data[i];
		if (iData.Skip)
			continue;

		if (iData.MethodType == RENAMEFILE)
		{
			if (Test)
				continue;

			// Preserve the existing case of the file name.
			CFileFind finder;
			if (finder.FindFile(iData.FileToModify))
			{
				finder.FindNextFile();
				iData.FileToModify = finder.GetFilePath();
			}
			bool mkdir = true;
			if (iData.FileToCopy.IsEmpty())
			{
				mkdir = false;
				iData.FileToCopy = GetBackupName(iData);
			}
			if (!SHRenameFile(iData.FileToModify,iData.FileToCopy,mkdir))
			{
				MINORF("%s:%u: SHRenameFile failed ('%s' to '%s').", iData.XMLFileName, iData.DataLineNumber, iData.FileToModify, iData.FileToCopy);
			}
			RestoreFiles.AddHead(iData.FileToCopy);
			RestoreFiles.AddHead(iData.FileToModify);
			continue;
		}

		CString buf;
		if (FileBuffer.IsEmpty())
		{
			buf = GetBackupName(iData);
			if (Test && PathFileExists(iData.FileToModify) && !PathFileExists(buf))
			{
				// Preserve the existing case of the file name.
				CString tmp = iData.FileToModify;
				CFileFind finder;
				finder.FindFile(tmp);
				finder.FindNextFile();
				int path = buf.ReverseFind('\\');
				buf.Truncate(path+1);
				buf += finder.GetFileName();
				tmp = finder.GetFilePath();
				finder.Close();

				if (!SHRenameFile(tmp, buf, false))
				{
					MAJORF("%s:%u: failed to create backup (move '%s' to '%s').", iData.XMLFileName, iData.DataLineNumber, tmp, buf);
				}
				RestoreFiles.AddHead(buf);
				RestoreFiles.AddHead(tmp);
			}
		}

		if (iData.MethodType == COPYFILE)
		{
			if (Test)
			{
				if (iData.subType != MSData::SubType::Cache)
				{
					CString tmp = iData.FileToModify;
					CopyLoc[tmp.MakeLower()] = iData.FileToCopy;
				}
				continue;
			}

			if (theDlg->bEnableModCaching && iData.subType == MSData::SubType::Cache && PathFileExists(iData.FileToModify) && FilesEqual(iData.FileToCopy, iData.FileToModify))
				continue;

			if (!SHCopyFile(iData.FileToCopy, iData.FileToModify, !(theDlg->bEnableModCaching && iData.subType == MSData::SubType::Cache), theDlg->bEnableLinking))
			{
				CString pos;
				if (iData.DataLineNumber)
					pos.Format("%s:%u: ", iData.XMLFileName, iData.DataLineNumber);
				MINOR(pos + "SHCopyFile failed ('" + iData.FileToCopy + "' to '" + iData.FileToModify + "').");
			}
			else if (!PathFileExists(buf))
			{
				RestoreFiles.AddHead("");
				RestoreFiles.AddHead(iData.FileToModify);
			}

			if (theDlg->MakeFilesReadOnly)
				MakeReadOnly(iData.FileToModify, true);

			if (!iData.ScanFile)
				continue;
		}

		CString FileToModify = iData.FileToModify;
		if (Test)
		{
			CMapStringToString::CPair* pair;
			pair = CopyLoc.PLookup(FileToModify.MakeLower());
			if (pair == NULL)
				FileToModify = iData.FileToModify; // restore case
			else
				FileToModify = pair->value;
		}
		if (FileBuffer.IsEmpty())
		{
			if (!PathFileExists(FileToModify))
			{
				if (!PathFileExists(buf))
				{
					if (!iData.newFile)
					{
						MINORF("%s:%u: file '%s' doesn't exist.", iData.XMLFileName, iData.DataLineNumber, FileToModify);
					}
					else if (Test)
					{
						RestoreFiles.AddHead("");
						RestoreFiles.AddHead(FileToModify);
					}
				}
				else if (iData.MethodType == HEXEDIT)
				{
					if (Test)
						FileToModify = buf;
					else
						SHCopyFile(buf, iData.FileToModify, false);
				}
				else
				{
					int retVal;
					if (iData.subType == MSData::SubType::Restart || iData.subType == MSData::SubType::SaveGame)
						retVal = FLS1(buf,iData.FileToModify);
					else
						retVal = Bini(buf,iData.FileToModify);
					if (retVal != 0)
					{
						if (retVal == 3)
						{
							FileToModify = buf;
						}
						else
						{
							MINORF("Problem converting file '" + iData.FileToModify + "'.");
						}
					}
					else
						FileToModify = iData.FileToModify;
				}
			}
			else if (iData.MethodType == HEXEDIT && theDlg->bEnableLinking && !Sequential)
			{
				// Editing a file linked from the mod requires breaking the link.
				CString tmp = FileToModify + ".tmp";
				MakeReadOnly(FileToModify, false);
				MoveFile(FileToModify, tmp);
				CopyFile(tmp, FileToModify, FALSE);
				DeleteFile(tmp);
			}
		}

		if (FileBuffer.IsEmpty() && !iData.newFile && iData.MethodType != HEXEDIT)
		{
			CString buf;
			if (!ReadFile(FileToModify,FileBuffer,&buf))
			{
				MINOR(buf);
			}
			LineNumber = 0;
		}

		CArray<MyCStringArray>& Section = iData.Section;
		CArray<MyCStringArray>& Source = iData.Source;
		CArray<MyCStringArray>& Dest = iData.Dest;

		bool group = (iData.numTimes == -2);
		bool infinite = (iData.numTimes <= 0);
		int repeat = (infinite) ? INT_MAX-1 : iData.numTimes;
		if (iData.StartLine != 0)
		{
			LineNumber = iData.StartLine - 1;
			if (LineNumber > FileBuffer.GetUpperBound())
			{
				LineNumber = 0;
				if (Analyze)
					theDlg->Logf("%s:%u: start line (%d) greater than file length (%d)", iData.XMLFileName, iData.DataLineNumber, iData.StartLine, FileBuffer.GetCount());
			}
		}
		else if (infinite && !group)
			LineNumber = 0;
		int source = -1, dest = -1;
		int startLine = LineNumber;
		int NextLine = -1;
		switch(iData.MethodType)
		{
		case FILEAPPEND:
			if (!Source[0].IsEmpty())
			{
				if (!FileBuffer.IsEmpty() && !FileBuffer[FileBuffer.GetUpperBound()].IsEmpty() && !Source[0][0].IsEmpty())
					FileBuffer.Add("");
				FileBuffer.Append(Source[0]);
			}
			break;
			
		case SECTIONAPPEND:
			for (int l=0;l<Section.GetCount();l++)
			{
				if (source < Source.GetUpperBound())
					source++;

				if (repeat != 1)
					LineNumber = startLine;
				for (int k = 1; k <= repeat; k++)
				{
					FINDSECTION
					if (Source[source][0][0] == '[')
						FileBuffer.InsertAt(SectionEnd++,"");
					FileBuffer.InsertAt(SectionEnd,&Source[source]);
					LineNumber = SectionEnd + Source[source].GetCount();
				}
			}
			break;

		case SECTIONREPLACE:
			if (Dest.IsEmpty())
			{
				// Replace the entire section (including header) with the source.
				int k = 1; // for the macro
				for (int l=0;l<Section.GetCount();l++)
				{
					FINDSECTION
					FileBuffer.RemoveAt(LineNumber,SectionEnd - LineNumber);
					FileBuffer.InsertAt(LineNumber,&Source[l]);
					LineNumber += Source[l].GetCount();
				}
			}
			else if (Source.IsEmpty())
			{
				// Delete each line of dest from each section.
				for (int l=0;l<Section.GetCount();l++)
				{
					if (dest < Dest.GetUpperBound())
						dest++;

					if (repeat != 1)
						LineNumber = startLine;
					for (int k = 1; k <= repeat; k++)
					{
						FINDSECTION
						int firstLine = SectionBeg;
						for (int j = 0; j < Dest[dest].GetCount() && firstLine != SectionEnd; j++)
						{
							if (FileSearch(Dest[dest][j],FileBuffer,firstLine,SectionBeg,SectionEnd))
							{
								if (sectionWrapped)
									theDlg->Logf("Wrapped: %s:%u: line(s) within dest:", iData.XMLFileName, iData.DestLineNumber[dest]);
							
								FileBuffer.RemoveAt(firstLine);
								SectionEnd--;
							}
							else
							{
								MINOR(NotFound(iData.XMLFileName, iData.DestLineNumber[l], "dest", k, Dest[l][j], iData.FileToModify));
							}
						}
						LineNumber = SectionEnd;
					}
				}
			}
			else if (Source.GetCount() == 1 && Dest.GetCount() != 1)
			{
				if (Section.GetCount() == 1)
				{
					// Replace each dest in the section with the source.
					for (int k = 1; k <= repeat; k++)
					{
						int l = 0;
						FINDSECTION
						for (int j=0;j<Dest.GetCount();j++)
						{
							int destLine = SectionBeg;
							if (FileSearch(Dest[j],FileBuffer,destLine,SectionEnd))
							{
								FileBuffer.RemoveAt(destLine,Dest[j].GetCount());
								FileBuffer.InsertAt(destLine,&Source[0]);
								SectionEnd += Source[0].GetCount() - Dest[j].GetCount();
							}
							else
							{
								MINOR(NotFound(iData.XMLFileName, iData.DestLineNumber[j], "dest", k, Dest[j], iData.FileToModify));
							}
						}
						LineNumber = SectionEnd;
					}
				}
				else
				{
					// Replace dest in each section with the source.
					for (int l=0;l<Section.GetCount();l++)
					{
						if (repeat != 1)
							LineNumber = startLine;
						for (int k = 1; k <= repeat; k++)
						{
							FINDSECTION
							if (FileSearch(Dest[l],FileBuffer,SectionBeg,SectionEnd))
							{
								FileBuffer.RemoveAt(SectionBeg,Dest[l].GetCount());
								FileBuffer.InsertAt(SectionBeg,&Source[0]);
								LineNumber = SectionEnd + Source[0].GetCount() - Dest[l].GetCount();
							}
							else
							{
								MINOR(NotFound(iData.XMLFileName, iData.DestLineNumber[l], "dest", k, Dest[l], iData.FileToModify));
							}
						}
					}
				}
			}
			else if (Section.GetCount() == 1)
			{
				// Replace each dest/source pair within the section.
				for (int k = 1; k <= repeat; k++)
				{
					int l = 0;
					FINDSECTION
					for (int j=0;j<Dest.GetCount();j++)
					{
						int destLine = SectionBeg;
						if (FileSearch(Dest[j],FileBuffer,destLine,SectionEnd))
						{
							FileBuffer.RemoveAt(destLine,Dest[j].GetCount());
							FileBuffer.InsertAt(destLine,&Source[j]);
							SectionEnd += Source[j].GetCount() - Dest[j].GetCount();
						}
						else
						{
							MINOR(NotFound(iData.XMLFileName, iData.DestLineNumber[j], "dest", k, Dest[j], iData.FileToModify));
						}
					}
					LineNumber = SectionEnd;
				}
			}
			else
			{
				// Match each section with dest & source; extra sections get the last pair.
				for (int l=0;l<Section.GetCount();l++)
				{
					if (dest < Dest.GetUpperBound())
						dest++;

					if (repeat != 1)
						LineNumber = startLine;
					for (int k = 1; k <= repeat; k++)
					{
						FINDSECTION
						if (FileSearch(Dest[dest],FileBuffer,SectionBeg,SectionEnd))
						{
							FileBuffer.RemoveAt(SectionBeg,Dest[dest].GetCount());
							FileBuffer.InsertAt(SectionBeg,&Source[dest]);
							LineNumber = SectionEnd + Source[dest].GetCount() - Dest[dest].GetCount();
						}
						else
						{
							MINOR(NotFound(iData.XMLFileName, iData.DestLineNumber[dest], "dest", k, Dest[dest], iData.FileToModify));
						}
					}
				}
			}
			break;

		case MULTISECTIONREPLACE:
			for (int l = 0; l < Section.GetCount(); l += 2)
			{
				int k = 1; // for the macro
				FINDSECTION
				SectionBeg = -1;
				if (FindSection(Section[l+1], FileBuffer, SectionEnd, SectionBeg) < 0)
				{
					MINOR(NotFound(iData.XMLFileName, iData.SectionLineNumber[l+1], "section", 1, Section[l+1], iData.FileToModify));
				}
				if (sectionWrapped)
					theDlg->Logf("Wrapped: %s:%u: line(s) within section:", iData.XMLFileName, iData.SectionLineNumber[l+1]);
							
				FileBuffer.RemoveAt(LineNumber, SectionEnd - LineNumber);
				if (!Source.IsEmpty() && !Source[l/2].IsEmpty())
				{
					FileBuffer.InsertAt(LineNumber, &Source[l/2]);
					LineNumber += Source[l/2].GetCount();
				}
			}
			break;

		case SECTIONTRANSFORM:
			// Substitute each line in dest with corresponding line from source.
			for (int l=0;l<Section.GetCount();l++)
			{
				if (dest < Dest.GetUpperBound())
					dest++;

				if (repeat != 1)
					LineNumber = startLine;
				for (int k = 1; k <= repeat; k++)
				{
					FINDSECTION
					int begLine = SectionBeg;
					for (int j = 0; j < Dest[dest].GetCount(); j++)
					{
						if (FileSearch(Dest[dest][j],FileBuffer,begLine,SectionBeg,SectionEnd))
						{
							if (sectionWrapped)
								theDlg->Logf("Wrapped: %s:%u: line(s) within dest:", iData.XMLFileName, iData.DestLineNumber[dest]);
							
							FileBuffer[begLine++] = Source[dest][j];
						}
						else
						{
							MINOR(NotFound(iData.XMLFileName, iData.DestLineNumber[dest], "dest", k, Dest[dest][j], iData.FileToModify));
						}
					}
					LineNumber = SectionEnd;
				}
			}
			break;

		case SECTIONINSERT:
			if (Section.GetCount() == 1)
			{
				// Insert each source into the section.
				for (int k = 1; k <= repeat; k++)
				{
					int l = 0;
					FINDSECTION
					for (int j=0;j<Source.GetCount();j++)
					{
						int destLine = SectionBeg;
						if (Dest.IsEmpty() || Dest[j].IsEmpty())
						{
							if (iData.InsertAfter)
								destLine = SectionEnd;
						}
						else if (FileSearch(Dest[j],FileBuffer,destLine,SectionEnd))
						{
							if (iData.InsertAfter)
								destLine += Dest[j].GetCount();
						}
						else
							MINOR(NotFound(iData.XMLFileName, iData.DestLineNumber[j], "dest", k, Dest[j], iData.FileToModify));

						FileBuffer.InsertAt(destLine,&Source[j]);
						SectionEnd += Source[j].GetCount();
					}
					LineNumber = SectionEnd;
				}
			}
			else
			{
				// Insert each source into each section; extra sections get the last source.
				for (int l=0;l<Section.GetCount();l++)
				{
					if (source < Source.GetUpperBound())
						source++;

					if (repeat != 1)
						LineNumber = startLine;
					for (int k = 1; k <= repeat; k++)
					{
						FINDSECTION
						if (Dest.IsEmpty() || Dest[source].IsEmpty())
						{
							if (iData.InsertAfter)
								SectionBeg = SectionEnd;
						}
						else if (FileSearch(Dest[source],FileBuffer,SectionBeg,SectionEnd))
						{
							if (iData.InsertAfter)
								SectionBeg += Dest[source].GetCount();
						}
						else
							MINOR(NotFound(iData.XMLFileName, iData.DestLineNumber[source], "dest", k, Dest[source], iData.FileToModify));

						FileBuffer.InsertAt(SectionBeg,&Source[source]);
						LineNumber = SectionEnd + Source[source].GetCount();
					}
				}
			}
			break;

		case SECTIONDELETE:
			for (int l=0;l<Section.GetCount();l++)
			{
				if (repeat != 1)
					LineNumber = startLine;
		 		for (int k = 1; k <= repeat; k++)
				{
					int searchStart = LineNumber;
					int SectionEnd = (repeat == 1) ? LineNumber : -1;
					if (FindSection(Section[l],FileBuffer,LineNumber,SectionEnd) < 0)
					{
						// Not finding a section means it's as good as deleted.
						if (Analyze)
							theDlg->Logf(Warning + NotFound(iData.XMLFileName, iData.SectionLineNumber[l], "section", k, Section[l], iData.FileToModify));
						break;
					}
					if (Analyze)
					{
						if (sectionWrapped)
							theDlg->Logf("Wrapped: %s:%u: line(s) within section:", iData.XMLFileName, iData.SectionLineNumber[l]);
						if (LineNumber < searchStart)
							theDlg->Logf("Wrapped: %s:%u: found at %d, started at %d.", iData.XMLFileName, iData.SectionLineNumber[l], LineNumber+1, searchStart+1);
					}							
					if (l == iData.Next)
						NextLine = LineNumber;

					// Include the empty lines before the next section.
					while (SectionEnd < FileBuffer.GetCount() && FileBuffer[SectionEnd].IsEmpty())
						SectionEnd++;

					FileBuffer.RemoveAt(LineNumber,SectionEnd-LineNumber);
				}
			}
			break;

		case FILEREPLACE:
			for (int j=0;j<Dest.GetCount();j++)
			{
				if (source < Source.GetUpperBound())
					source++;

				if (repeat != 1)
					LineNumber = startLine;
				for (int k = 1; k <= repeat; k++)
				{
					int searchStart = LineNumber;
					int stopLine = (repeat == 1) ? LineNumber : -1;
					if (FileSearch(Dest[j],FileBuffer,LineNumber,stopLine))
					{
						if (Analyze && LineNumber < searchStart)
							theDlg->Logf("Wrapped: %s:%u: found at %d, started at %d.", iData.XMLFileName, iData.DestLineNumber[j], LineNumber+1, searchStart+1);
						if (j == iData.Next)
							NextLine = LineNumber;

						FileBuffer.RemoveAt(LineNumber,Dest[j].GetCount());
						if (!Source.IsEmpty())
						{
							FileBuffer.InsertAt(LineNumber,&Source[source]);
							LineNumber += Source[source].GetCount();
						}
					}
					else
					{
						CHECKREPEAT
						MINOR(NotFound(iData.XMLFileName, iData.DestLineNumber[j], "dest", k, Dest[j], iData.FileToModify));
					}
				}
			}
			break;

		case FILETRANSFORM:
			for (int j=0;j<Dest[0].GetCount();j++)
			{
				if (repeat != 1)
					LineNumber = startLine;
				for (int k = 1; k <= repeat; k++)
				{
					int searchStart = LineNumber;
					int stopLine = (repeat == 1) ? LineNumber : -1;
					if (FileSearch(Dest[0][j],FileBuffer,LineNumber,stopLine))
					{
						if (Analyze && LineNumber < searchStart)
							theDlg->Logf("Wrapped: %s:%u: found '%s' at %d, started at %d.", iData.XMLFileName, iData.DestLineNumber[0], Dest[0][j], LineNumber+1, searchStart+1);
						if (j == iData.Next)
							NextLine = LineNumber;

						FileBuffer[LineNumber++] = Source[0][j];
					}
					else
					{
						CHECKREPEAT
						MINOR(NotFound(iData.XMLFileName, iData.DestLineNumber[0], "dest", k, Dest[0][j], iData.FileToModify));
					}
				}
			}
			break;

		case FILEINSERT:
			for (int j=0;j<Source.GetCount();j++)
			{
				if (repeat != 1)
					LineNumber = startLine;
				for (int k = 1; k <= repeat; k++)
				{
					int searchStart = LineNumber;
					int stopLine = (repeat == 1) ? LineNumber : -1;
					int destLine;
					if (Dest.IsEmpty() || Dest[j].IsEmpty())
						destLine = (iData.InsertAfter) ? FileBuffer.GetCount() : 0;
					else if (FileSearch(Dest[j],FileBuffer,LineNumber,stopLine))
					{
						if (Analyze && LineNumber < searchStart)
							theDlg->Logf("Wrapped: %s:%u: found at %d, started at %d.", iData.XMLFileName, iData.DestLineNumber[j], LineNumber+1, searchStart+1);
						if (j == iData.Next)
							NextLine = LineNumber;

						destLine = LineNumber;
						if (iData.InsertAfter)
							destLine += Dest[j].GetCount();
						LineNumber += Dest[j].GetCount() + Source[j].GetCount();
					}
					else
					{
						CHECKREPEAT
						MINOR(NotFound(iData.XMLFileName, iData.DestLineNumber[j], "dest", k, Dest[j], iData.FileToModify));
					}
					FileBuffer.InsertAt(destLine,&Source[j]);
				}
			}
			break;

		case SECTIONMODIFY:
			for (int l=0;l<Section.GetCount();l++)
			{
				if (source < Source.GetUpperBound())
					source++;

				if (repeat != 1)
					LineNumber = startLine;
				for (int k = 1; k <= repeat; k++)
				{
					FINDSECTION

					if (Source[source].GetCount() == 2)
					{
						SetValue(Source[source][0], Source[source][1], FileBuffer, SectionBeg, SectionEnd);
					}
					else
					{
						CMapStringToPtr keys;
						CreateKeys(FileBuffer, keys, SectionBeg, SectionEnd);
						for (int i = 0; i < Source[source].GetCount(); i += 2)
						{
							SetValue(Source[source][i], Source[source][i+1], FileBuffer, keys, SectionBeg, SectionEnd);
						}
					}
					
					LineNumber = SectionEnd;
				}
			}
			break;

		case HEXEDIT:
		{
			CFile myFile;
			CFileException fileException;
			if (!myFile.Open(FileToModify, CFile::modeReadWrite | CFile::shareDenyNone, &fileException))
			{
				fileException.ReportError();
				MINORF("%s:%u: Can't open file '%s' (error %u).", iData.XMLFileName, iData.DataLineNumber, FileToModify, fileException.m_cause);
			}
			if (Test)
			{
				// Verify Freelancer.exe is not protected, DLLs are v1.1.
				int path = FileToModify.ReverseFind('\\');
				CString name = FileToModify.Mid(path+1);
				name.MakeLower();
				if (name == "freelancer.exe")
				{
					UINT val = 0;
					myFile.Seek(0x1000, CFile::SeekPosition::begin);
					myFile.Read(&val, 4);
					if (val != 0x5C732CA1)
					{
						MINORF("%s:%u: '%s' is %s.", iData.XMLFileName, iData.DataLineNumber, FileToModify,
							(val == 0x5C632CA1) ? "the trial version" : "protected (or compressed)");
					}
				}
				else 
				{
					int offset = 0;
					if (name == "common.dll")
						offset = 0x1B1052;
					else if (name == "content.dll")
						offset = 0x140052;
					else if (name == "server.dll")
						offset = 0xBD052;
					else if (name == "dalib.dll")
						offset = 0xA052;
					else if (name == "remoteclient.dll")
						offset = 0x48052;
					if (offset != 0)
					{
						char ver[8];
						ver[7] = '\0';
						myFile.Seek(offset, CFile::SeekPosition::begin);
						myFile.Read(ver, 7);
						if (strcmp(ver, "ver1254") != 0)
						{
							MINORF("%s:%u: '%s' is not v1.1 (or is compressed).", iData.XMLFileName, iData.DataLineNumber, FileToModify);
						}
					}
				}
				myFile.Close();
				continue;
			}
			CStringArray HexEdit;
			HexEdit.Copy(Source[0]);
			for (int j = 0; j < HexEdit.GetCount(); j++)
			{
				CString errMsg;
				if (ParseOptions(j, HexEdit, errMsg) < 0)
					LOGERROR(errMsg);
			}
			for (int l=0;l<HexEdit.GetCount();l++)
			{
				int pos = 0;
				CString token = HexEdit[l].Tokenize(" \t=,:", pos);
				char* end;
				int offset = (int)strtoul(token, &end, 16);
				if (*end != '\0' || myFile.Seek(offset, CFile::SeekPosition::begin) != offset)
				{
					MINORF("%s:%u: invalid offset '%s'.", iData.XMLFileName, iData.DataLineNumber, token);
				}
				while (true)
				{
					int start_pos = pos;
					token = HexEdit[l].Tokenize(" \t=,:", pos);
					if (token.IsEmpty())
						break;
					if (token[0] == '"' || (token[0] == 'L' && token[1] == '"'))
					{
						int start = HexEdit[l].Find('"', start_pos) + 1;
						int pos = HexEdit[l].Find('"', start);
						if (pos < 0)
							pos = HexEdit[l].GetLength();
						if (token[0] == 'L')
						{
							BSTR b = HexEdit[l].AllocSysString();
							myFile.Write(b + start, (pos - start) * 2);
							SysFreeString(b);
						}
						else
							myFile.Write(HexEdit[l].GetString() + start, pos - start);
						pos++;
						continue;
					}
					char type = token[token.GetLength()-1];
					int ival;
					float fval;
					double dval;
					switch (type)
					{
					case 'b':
						ival = (token[0] == '-') ? (int)strtol(token, 0, 10) : (int)strtoul(token, 0, 10);
						if (ival < -128 || ival > 255)
							MINORF("%s:%u: value '%s' out of range (-128..255).", iData.XMLFileName, iData.DataLineNumber, token);
						myFile.Write(&ival, 1); 
						break;
					case 'w':
						ival = (token[0] == '-') ? (int)strtol(token, 0, 10) : (int)strtoul(token, 0, 10);
						if (ival < -32768 || ival > 65535)
							MINORF("%s:%u: value '%s' out of range (-32768..65535).", iData.XMLFileName, iData.DataLineNumber, token);
						myFile.Write(&ival, 2); 
						break;
					case 'i':
						ival = (token[0] == '-') ? (int)strtol(token, 0, 10) : (int)strtoul(token, 0, 10);
						myFile.Write(&ival, 4); 
						break;
					case 'f':
						fval = (float)ToDouble(token);
						myFile.Write(&fval, 4); 
						break;
					case 'd':
						dval = ToDouble(token);
						myFile.Write(&dval, 8); 
						break;
					default:
						do
						{
							if (sscanf(token, "%2x", &ival) != 1)
								MINORF("%s:%u: invalid hexadecimal number '%.2s'.", iData.XMLFileName, iData.DataLineNumber, token);
							myFile.Write(&ival, 1);
							token = token.Mid(2);
						} while (!token.IsEmpty());
						break;
					}
				}
			}
			myFile.Close();
			break;
		}
		}
		if (NextLine != -1)
			LineNumber = NextLine;
		else if (iData.Next == -1)
			LineNumber = startLine;

		while (i+1 < Data.GetCount() && Data[i+1].Skip)
		{
			i++;
			theDlg->ProgressCtrl.StepIt();
		}
		Sequential = (i+1 < Data.GetCount() &&
					  Data[i+1].MethodType != COPYFILE && Data[i+1].MethodType != RENAMEFILE &&
					  iData.FileToModify.CompareNoCase(Data[i+1].FileToModify) == 0);

		if (!Test)
		{
			ScanFile |= iData.ScanFile;
			if (Sequential)
				continue;

			// Do option first, since it may add resources.
			if (ScanFile & MSData::ScanType::Option)
			{
				CString errMsg;
				for (int j=0;j<FileBuffer.GetCount();)
				{
					int changed = ParseOptions(j, FileBuffer, errMsg);
					if (changed == 0)
					{
						j++;
						continue;
					}
					if (changed < 0)
						LOGERROR(errMsg);
					if (ScanFile & MSData::ScanType::Resource)
					{
						j += changed;
						continue;
					}
					do
					{
						if (!ParseResources(FileBuffer[j], ResDLL, errMsg))
							LOGERROR(errMsg);
						j++;
					} while (--changed > 0);
				}
			}
			if (ScanFile & MSData::ScanType::Resource)
			{
				CString errMsg;
				for (int j=0;j<FileBuffer.GetCount();j++)
				{
					if (!ParseResources(FileBuffer[j], ResDLL, errMsg))
						LOGERROR(errMsg);
				}
			}
			ScanFile = 0;

			if (iData.MethodType != HEXEDIT)
			{
				CString buffer;
				if (!WriteFile(iData.FileToModify,FileBuffer,&buffer))
				{
					MINORF(buffer);
				}
			}

			if (theDlg->MakeFilesReadOnly)
				MakeReadOnly(iData.FileToModify,true);
		}

		if (!Sequential)
			FileBuffer.RemoveAll();
	}
	
	if (!Test && ResDLL.MakeResourceDLL())
	{
		ResDLLFileName = ResDLL.DestDllFileName;
		CString line;

		CString FLIni = theDlg->FLIni;

		if (!ReadFile(FLIni,FileBuffer,&line))
		{
			LOGERROR(line);
		}

		LineNumber = 0;
		int SectionEnd = -1;
		if (FindSection("[Resources]",FileBuffer,LineNumber,SectionEnd) < 0)
		{
			LOGERROR("can't find [Resources] section in freelancer.ini!");
		}

		FileBuffer.InsertAt(SectionEnd,"DLL = " + ResDLLFileName + " ;added by FLMM. DO NOT EDIT");

		CString buf = BackupDir + FLIni.Mid(theDlg->Directory.GetLength()-1);
		if (!PathFileExists(buf))
		{
			SHRenameFile(FLIni,buf,false);
			RestoreFiles.AddHead(buf);
			RestoreFiles.AddHead(FLIni);
		}

		if (!WriteFile(FLIni,FileBuffer,&line))
		{
			LOGERROR(line);
		}
	}

	theDlg->ProgressCtrl.StepIt();

	if (!Test)
	{
		if (!RestoreFiles.IsEmpty())
			SetActivationState(true);
	}
	else if (Analyze)
		theDlg->Logf("Analysis completed in %.3g seconds.", (clock() - begin_clock) / (double)CLOCKS_PER_SEC);

	return true;
}

// LineNumber: [in] line to start the search
//			   [out] the section header (unchanged if not found)
// SectionEnd: [in] line to stop the search (-1 for no wrap)
//			   [out] line to append to the section
// returns: the first non-blank line of the section, or -1 if not found
int CModScript::FindSection(const CString& Section, CStringArray& FileBuffer, int& LineNumber, int& SectionEnd)
{
	if (Section[0] != '[')
		return -1;

	if (!FileSearch(Section, FileBuffer, LineNumber, SectionEnd))
		return -1;

	int first = LineNumber;
	while (true)
	{
		if (++first == FileBuffer.GetCount() || FileBuffer[first][0] == '[')
		{
			SectionEnd = first;
			return first;
		}
		if (!FileBuffer[first].IsEmpty())
			break;
	}
	int i = first;
	while (++i < FileBuffer.GetCount() && FileBuffer[i][0] != '[')
		;//do nothing
	while (FileBuffer[i-1].IsEmpty())
		i--;
	SectionEnd = i;

	return first;
}

int CModScript::FindSection(CStringArray& Section, CStringArray& FileBuffer, int& LineNumber, int& SectionEnd)
{
	CString& header = Section[0];
	int StopLine = SectionEnd;
	if (StopLine == 0)
		StopLine = FileBuffer.GetCount();
	while (true)
	{
		int first = FindSection(header, FileBuffer, LineNumber, SectionEnd);
		if (first < 0)
			return -1;
		if (SectionEnd - first >= Section.GetCount() - 1)
		{
			bool found = true;
			int startLine = first;
			for (int i = 1; i < Section.GetCount(); ++i)
			{
				found = FileSearch(Section[i], FileBuffer, startLine, first, SectionEnd);
				if (!found)
					break;
				startLine++;
			}
			if (found)
				return first;
		}
		LineNumber = SectionEnd;
		if (SectionEnd == StopLine)
			return -1;
		SectionEnd = StopLine;
	}
}

bool CModScript::FileSearch(CString SearchString, CStringArray& FileBuffer, int& LineNumber, int StartLine, int StopLine)
{
	sectionWrapped = false;

	if (LineNumber >= StopLine || LineNumber < StartLine)
		LineNumber = StartLine;

	if (FileSearch(SearchString, FileBuffer, LineNumber, StopLine))
		return true;

	if (LineNumber == StartLine)
		return false;

	StopLine = LineNumber;
	LineNumber = StartLine;
	bool rc = FileSearch(SearchString, FileBuffer, LineNumber, StopLine);
	
	if (rc && Analyze)
	{
		sectionWrapped = true;
		theDlg->Logf("\t%s", SearchString);
	}
	
	return rc;
}

// LineNumber: [in] line to start the search
//			   [out] line containing SearchString (unchanged if not found)
// StopLine: < 0 to stop at EOF
//			 <= LineNumber to continue search from beginning
//			 > LineNumber to stop at that point
bool CModScript::FileSearch(CString SearchString, CStringArray& FileBuffer, int& LineNumber, int StopLine)
{
	if (LineNumber < 0)
		LineNumber = 0;
	else if (LineNumber >= FileBuffer.GetCount())
	{
		if (StopLine < 0 || StopLine > LineNumber)
			return false;
		LineNumber = 0;
	}
	
	if (StopLine < 0 || StopLine > FileBuffer.GetCount())
		StopLine = FileBuffer.GetCount();

	int i, start;
	i = start = LineNumber;
	if (SearchString[0] == '[')
	{
		while (true)
		{
			if (FileBuffer[i][0] == '[')
			{
				if (FileBuffer[i].GetLength() == SearchString.GetLength() &&
					FileBuffer[i].CompareNoCase(SearchString) == 0)
				{
					LineNumber = i;
					return true;
				}
				if (bNextSectionOnly)
					return false;
			}
			if (++i == StopLine || i == FileBuffer.GetCount())
			{
				if (start == 0 || start < StopLine)
					return false;
				i = start = 0;
			}
		}
	}
	else
	{
		while (true)
		{
			if (IniCompare(FileBuffer[i], SearchString))
			{
				LineNumber = i;
				return true;
			}
			if (++i == StopLine || i == FileBuffer.GetCount())
			{
				if (start == 0 || start < StopLine)
					return false;
				i = start = 0;
			}
		}
	}
}

bool CModScript::FileSearch(CStringArray& SearchString, CStringArray& FileBuffer, int& LineNumber, int StopLine)
{
	int i = LineNumber;
	// Using "FileSearch(SearchString[0], ..." generates an ICE (2008 SP1 Express).
	CString& first = SearchString[0];
	while (FileSearch(first, FileBuffer, i, StopLine))
	{
		if (i+SearchString.GetCount() > FileBuffer.GetCount())
		{
			if (StopLine < 0 || StopLine > i)
				return false;
			i = 0;
			continue;
		}
		for (int j=1;;j++)
		{
			if (j == SearchString.GetCount())
			{
				LineNumber = i;
				return true;
			}
			if (!IniCompare(FileBuffer[i+j], SearchString[j]))
				break;
		}
		i++;
	}

	return false;
}

bool CModScript::IniCompare(const CString& line1, const CString& line2)
{
	// Leading and trailing spaces are removed when reading the file.
	LPCSTR val1 = line1.GetString(), val2 = line2.GetString();
	while (true)
	{
		if (tolower(*val1) != tolower(*val2))
		{
			while (isspace(*val1))
				val1++;
			while (isspace(*val2))
				val2++;
			if ((*val1 == '=' || *val1 == '\0') && (*val2 == '=' || *val2 == '\0'))
				break;
			return false;
		}
		if (*val1 == '=' || *val1 == '\0')
			break;
		val1++;
		val2++;
	}

	if (*val1 == '=')
		while (isspace(*++val1)) ;
	if (*val2 == '=')
		while (isspace(*++val2)) ;

	// "key", "key =" and "key = true" are all the same.
	// (Actually, keys that really don't read the value could match anything,
	// but let's not consider that.)
	if (*val1 == '\0' || _stricmp(val1, "true") == 0)
		return (*val2 == '\0' || _stricmp(val2, "true") == 0);
	if (*val2 == '\0')
		return false;

	while (true)
	{
		LPCSTR beg1 = val1, beg2 = val2;
		while (true)
		{
			if (tolower(*val1) != tolower(*val2))
			{
				// They might not match as text, try as numbers.
				if ((isdigit(*beg1) || *beg1 == '-' || *beg1 == '.' || *beg1 == '+') &&
					(isdigit(*beg2) || *beg2 == '-' || *beg2 == '.' || *beg2 == '+'))
				{
					// Test sign explicitly.
					if (*beg1 == '-')
					{
						if (*beg2 != '-')
							return false;
					}
					else if (*beg2 == '-')
						return false;

					// The conversion to float should be enough to handle inaccuracies.
					float num1 = (float)strtod(beg1, (char**)&val1);
					while (isspace(*val1))
						val1++;
					if (*val1 != ',' && *val1 != '\0')
						return false;
					float num2 = (float)strtod(beg2, (char**)&val2);
					while (isspace(*val2))
						val2++;
					if (*val2 != *val1 || num1 != num2)
						return false;
					if (*val2 == '\0')
						return true;
					break;
				}
				while (isspace(*val1))
					val1++;
				while (isspace(*val2))
					val2++;
				if (*val1 != *val2)
					return false;
				if (*val1 == ',')
					break;
				return (*val1 == '\0');
			}
			if (*val1 == ',')
				break;
			if (*val1 == '\0')
				return true;
			val1++;
			val2++;
		}
		while (isspace(*++val1)) ;
		while (isspace(*++val2)) ;
	}
}

CString CModScript::NotFound(const CString& XMLFile, UINT LineNumber, LPCSTR type, int repeat, const CStringArray& search, const CString& file)
{
	CString msg = search[0];
	if (search.GetCount() > 1)
	{
		msg += "\\n";
		msg += search[1];
		if (search.GetCount() > 2)
			msg += "\\n...";
	}
	return NotFound(XMLFile, LineNumber, type, repeat, msg, file);
}

CString CModScript::NotFound(const CString& XMLFile, UINT LineNumber, LPCSTR type, int repeat, const CString& search, const CString& file)
{
	CString msg;
	msg.Format("%s:%u: ", XMLFile, LineNumber);
	msg += "Unable to find ";
	msg += type;
	if (repeat != 1)
	{
		CString tmp;
		tmp.Format(" (#%d)", repeat);
		msg += tmp;
	}
	msg += " '";
	msg += search;
	msg += "' in '";
	msg += file;
	msg += "'.";
	return msg;
}
	
bool CModScript::ReadFile(const CString& FileName, CStringArray& FileBuffer, CString* ErrorString)
{
	CFile myFile;
	CFileException fileException;

	FileBuffer.RemoveAll();

	if (!myFile.Open(FileName, CFile::modeRead | CFile::shareDenyNone, &fileException))
	{
		if (ErrorString)
		{
			//fileException.ReportError();
			ErrorString->Format("Can't open file '%s' (error %u).", FileName, fileException.m_cause);
		}
		return false;
	}
	// ReadString().Trim() is convenient, but oh so slow.
	int size = (int)myFile.GetLength();
	if (size == 0)
	{
		myFile.Close();
		return true;
	}
	char* buf = new char[size];
	myFile.Read(buf, size);
	myFile.Close();

	char* start = buf;
	char* end;
	char* bufend = buf+size;
	while (true)
	{
		while (start < bufend && (*start == ' ' || *start == '\t'))
			++start;
		char* nl = (char*)memchr(start, '\n', bufend - start);
		if (nl == NULL)
			nl = bufend;
		for (end = nl; --end >= start && CString::StrTraits::IsSpace(*end);)
			;//do nothing
		FileBuffer.Add(CString(start, end+1-start));
		if (++nl >= bufend)
			break;
		start = nl;
	}
	delete[] buf;
	return true;
}

bool CModScript::WriteFile(const CString& FileName, const CStringArray& FileBuffer, CString* ErrorString)
{
	CFile myFile;
	CFileException fileException;

	MakeReadOnly(FileName,false);
	// Explicitly delete an existing file, to break a possible link.
	DeleteFile(FileName);

	if (!myFile.Open(FileName,CFile::modeCreate | CFile::modeWrite,&fileException))
	{
		bool created = false;
		if (fileException.m_cause == ERROR_PATH_NOT_FOUND)
		{
			CreateNewDirectories(FileName);
			created = myFile.Open(FileName,CFile::modeCreate | CFile::modeWrite,&fileException);
		}
		if (!created)
		{
			fileException.ReportError();
			if (ErrorString)
				ErrorString->Format("Can't create file '%s' (error %u).", FileName, fileException.m_cause);
			return false;
		}
	}
	int size = 0;
	for (int j=0;j<FileBuffer.GetCount();j++)
		size += FileBuffer[j].GetLength() + 2;
	char* buf = new char[size];
	char* pos = buf;
	for (int j=0;j<FileBuffer.GetCount();j++)
	{
		memcpy(pos, FileBuffer[j], FileBuffer[j].GetLength());
		pos += FileBuffer[j].GetLength() + 2;
		memcpy(pos-2, "\r\n", 2);
	}
	myFile.Write(buf, size);
	myFile.Close();
	delete[] buf;
	return true;
}

bool CModScript::Deactivate(bool Test)
{
	bool RetVal = true;

	CStringArray FileList;
	if (!ReadFile(BackupDir + "\\File.lst", FileList))
		LOGERROR("File list '" + BackupDir + "\\File.lst' does not exist!");

	for (int i=0;i<FileList.GetCount();i++)
	{
		CString fnew, fold;
		fnew = FileList[i];
		if (fnew[0] == '#')
		{
			fnew.SetAt(0, '\\');
			fnew.Insert(0, theDlg->GetSavedGameDir());
		}
		else if (fnew[0] == '*')
		{
			fnew.SetAt(0, '\\');
			fold = BackupDir + "\\SinglePlayer" + fnew;
			fnew.Insert(0, theDlg->GetSavedGameDir());
		}
		else if (fnew[0] == '+')
		{
			fnew.Delete(0);
			fnew.Insert(0, theDlg->Directory);
		}
		else // space is removed by ReadFile
		{
			int tab = fnew.Find('\t');
			if (tab < 0)
			{
				fold = BackupDir;
				fold += '\\';
				fold += fnew;
			}
			else
			{
				fold = theDlg->Directory;
				fold += fnew.Mid(tab+1);
				fnew.Truncate(tab);
			}
			fnew.Insert(0, theDlg->Directory);
		}
		if (Test)
		{
			// Check the files that should exist, do exist.
			if (!fold.IsEmpty() && !PathFileExists(fold))
				LOGWARNING("unable to restore '" + fnew + "' because '" + fold + "' doesn't exist!");
		}
		else
		{
			if (!SHDeleteFile(fnew) && fold.IsEmpty() && GetLastError() != ERROR_FILE_NOT_FOUND)
			{
				LOGWARNING("SHDeleteFile failed: '" + fnew + "'.");
			}
			else if (!fold.IsEmpty())
			{
				if (!SHRenameFile(fold, fnew))
					LOGWARNING("SHRenameFile failed ('" + fold + "' to '" + fnew + "').");
			}
		}

		theDlg->ProgressCtrl.StepIt();
	}
	
	if (!Test)
	{
		ResDLLFileName.Empty();
		SetActivationState(false);
		CheckForSkips(true);
	}

	return RetVal;
}

void CModScript::SetActivationState(bool state)
{
	CIGRegistry myReg(HKEY_CURRENT_USER,"Software");
	if (myReg.DownLevel("Freelancer Mod Manager\\Activated",true))
	{
		if (state)
		{
			CString data,tmp2;

			for (int i=0;i<ModOption.GetCount();i++)
			{
				tmp2.Format("%d:%d",ModOption[i].Id,ModOption[i].selectedItem);
				if (i != 0)
					data += ',';
				data += tmp2;
			}
			if (!ResDLLFileName.IsEmpty())
				data += "-" + ResDLLFileName;
			if (!myReg.WriteString(ScriptDirTitle,data))
				theDlg->Log("Error: problem writing string to registry.");
			CStringArray activated;
			myReg.ReadStringArray("Order", activated);
			activated.Add(ScriptDirTitle);
			if (!myReg.WriteStringArray("Order", activated))
				theDlg->Log("Error: problem writing multistring to registry.");
		}
		else
		{
			myReg.DeleteValue(ScriptDirTitle);
			CStringArray activated;
			myReg.ReadStringArray("Order", activated);
			int index = 0;
			if (FileSearch(ScriptDirTitle, activated, index))
			{
				activated.RemoveAt(index);
				myReg.WriteStringArray("Order", activated);
			}
		}
	}
	else
		theDlg->Log("Error: can't find 'HKCU\\Software\\Freelancer Mod Manager\\Activated' in the registry!");

	Activated = state;

	//use new listserver if chosen
	if (theDlg->bUseNewListserver)
	{
		theDlg->ReplaceListserver();
	}
}

int CModScript::FindModOption(int id) const
{
	// Check for a straight one-based reference.
	if (id != 0 && id-1 < ModOption.GetCount() && id == ModOption[id-1].Id)
		return id-1;
	
	// Check for a straight zero-based reference.
	if (id < ModOption.GetCount() && id == ModOption[id].Id)
		return id;

	// Gotta do it the hard way.
	for (int i = 0; i < ModOption.GetCount(); i++)
	{
		if (id == ModOption[i].Id)
			return i;
	}

	// Option id doesn't exist.
	return -1;
}

int CModScript::FindModOptionItem(const CArray<MSOptionItem>& OptionItem, int id) const
{
	// Check for a straight one-based reference.
	if (id != 0 && id-1 < OptionItem.GetCount() && id == OptionItem[id-1].Id)
		return id-1;
	
	// Check for a straight zero-based reference.
	if (id < OptionItem.GetCount() && id == OptionItem[id].Id)
		return id;

	// Gotta do it the hard way.
	for (int i = 0; i < OptionItem.GetCount(); i++)
	{
		if (id == OptionItem[i].Id)
			return i;
	}

	// Item id doesn't exist.
	return -1;
}

int CModScript::CheckForConflicts(CModScript* ModScript)
{
	if (Header.Exclusive || ModScript->Header.Exclusive)
		return 2;

	if ((bModifiesResources || !ResDLLFileName.IsEmpty())
		&& ModScript->bModifiesResources)
		return 2;

	int RetVal = 0;

	// Generating a resource adds the DLL directly to FLIni, so the file comparison won't work.
	if (bModifiesFLIni && ModScript->bModifiesFLIni)
		RetVal = 1;

	for (int i=0;i<Data.GetCount();i++)
	{
		MSData& iData = Data[i];
		if (iData.Skip)
			continue;

		for (int j=0;j<ModScript->Data.GetCount();j++)
		{
			MSData& jData = ModScript->Data[j];
			if (jData.Skip)
				continue;

			if (iData.FileToModify.CompareNoCase(jData.FileToModify) == 0)
			{
				if (jData.MethodType == COPYFILE || iData.MethodType == RENAMEFILE || jData.MethodType == RENAMEFILE)
					return 2;

				RetVal = 1;

				// Earlier versions tested if the sections and dests were equal, returning 2 if so.
				// I don't think it's worth the trouble, particularly with all the variations I've introduced.
			}
		}
	}

	return RetVal;
}

bool CModScript::FindModFiles(bool Root)
{
	CFileFind finder;

	CHAR cwd[MAX_PATH];
	GetCurrentDirectory(MAX_PATH,cwd);
	CString Dir = cwd, CacheDir, CacheDirTitle;
	CacheDir = ScriptDir + "\\DATA\\cache";
	CacheDirTitle = CacheDir + "\\" + ScriptDirTitle;

	bool CacheFile = false;
	if (Dir.Left(CacheDir.GetLength()).CompareNoCase(CacheDir) == 0)
	{
		if (Dir.Left(CacheDirTitle.GetLength()).CompareNoCase(CacheDirTitle) == 0)
			CacheFile = true;
		else
			LOGERROR("cache files must be stored in 'DATA\\cache\\" + ScriptDirTitle + "'.");
	}

	bool SinglePlayer = (Dir.Right(13).CompareNoCase("\\SinglePlayer") == 0);

	BOOL bWorking = finder.FindFile();
	CString FileName;
	while (bWorking)
	{
		bWorking = finder.FindNextFile();

		// skip . and .. files; otherwise, we'd recur infinitely!
		if (finder.IsDots() || finder.IsHidden())
			continue;

		FileName = finder.GetFileName().MakeLower();

		// if it's a directory, recursively search it
		if (finder.IsDirectory())
		{
			if (Root && (FileName == "extras" || FileName == "options" || FileName == "update"))
				continue;
			SetCurrentDirectory(finder.GetFileName());
			bool rc = FindModFiles();
			SetCurrentDirectory("..");
			if (!rc)
				return false;
			continue;
		}

		if (Root && (FileName == "readme.txt" ||
					 FileName == "readme.html" ||
					 FileName == "installinfo.txt" ||
					 FileName.Right(4) == ".xml" ||
					 FileName.Right(4) == ".dll"))
			continue;

		if (FileName.Right(8) == ".flmmbak")
		{
			bFoundBak = true;
			continue;
		}

		CString filePath = finder.GetFilePath();

		if (ExplicitCopy[filePath])
			continue;

		MSData TmpData;

		if (CacheFile)
			TmpData.subType = MSData::SubType::Cache;

		TmpData.MethodType = COPYFILE;
		TmpData.FileToCopy = filePath;
		if (FileName == "restart.fl")
		{
			TmpData.FileToModify = theDlg->GetSavedGameDir() + "\\" + finder.GetFileName();
			TmpData.subType = MSData::SubType::Restart;
			bModifiesRestart = true;
		}
		else if (SinglePlayer)
		{
			TmpData.FileToModify = theDlg->GetSavedGameDir() + "\\" + finder.GetFileName();
			TmpData.subType = MSData::SubType::SaveGame;
		}
		else
		{
			TmpData.FileToModify = theDlg->Directory + TmpData.FileToCopy.Mid(ScriptDir.GetLength()+1);
			if (FileName == "freelancer.ini")
				bModifiesFLIni = true;
		}
		FileData.Add(TmpData);
	}
	finder.Close();

	return true;
}

void CModScript::CheckForSkips(bool Reset)
{
	if (Reset)
	{
		for (int i=0;i<ModOption.GetCount();i++)
			ModOption[i].selectedItem = ModOption[i].Item[0].Id;
	}

	for (int i=0;i<Data.GetCount();i++)
	{
		if (Data[i].OptionArray.IsEmpty())
			Data[i].Skip = false;
		else
		{
			Data[i].Skip = true;
			for (int j=0;j<Data[i].OptionArray.GetCount();j++)
			{
				int k = FindModOption(Data[i].OptionArray[j].OptionId);
				if (k < 0)
					continue;
				if (Data[i].OptionArray[j].ItemId == ModOption[k].selectedItem)
				{
					Data[i].Skip = false;
					break;
				}
			}
			if (Data[i].NotOption)
				Data[i].Skip ^= true;
		}
	}
}

int CModScript::ParseOptions(int line, CStringArray& FileBuffer, CString& errMsg)
{
	errMsg.Empty();

	int processed = 0;
	int opt = 0;
	while (true)
	{
		opt = FileBuffer[line].Find("OPTION", opt);
		if (opt < 0)
			return processed;
		opt += 6;
		char brack = FileBuffer[line][opt];
		if (brack == '(')
			brack = ')';
		else if (brack == '[')
			brack = ']';
		else
			continue;
		opt++;
		char* end;
		int itemid = 0;
		int optid = strtol(FileBuffer[line].GetString() + opt, &end, 10);
		if (*end == ',')
			itemid = strtol(end+1, &end, 10) - 1;
		if (*end != brack)
			continue;
		int index = FindModOption(optid);
		if (index < 0)
		{
			errMsg.Format("option id '%d' not found (in '%s').", optid, FileBuffer[line]);
			return -1;
		}
		const MSOptionItem& option = ModOption[index].Item[FindModOptionItem(ModOption[index].Item, ModOption[index].selectedItem)];

		if (brack == ']')
		{
			if (itemid < 0 || itemid >= option.Source.GetCount())
			{
				errMsg.Format("invalid source number '%d' of option '%d:%d' (in '%s').", itemid+1, index, ModOption[index].selectedItem, FileBuffer[line]);
				return -1;
			}
			FileBuffer.RemoveAt(line);
			FileBuffer.InsertAt(line, &option.Source[itemid]);
			return option.Source[itemid].GetCount();
		}

		if (itemid < 0 || itemid >= option.Value.GetCount())
		{
			errMsg.Format("invalid value number '%d' of option '%d:%d' (in '%s').", itemid+1, index, ModOption[index].selectedItem, FileBuffer[line]);
			return -1;
		}
		opt -= 7;
		FileBuffer[line].Delete(opt, end+1 - (FileBuffer[line].GetString()+opt));
		FileBuffer[line].Insert(opt, option.Value[itemid]);
		opt += option.Value[itemid].GetLength();
		processed = 1;
	}
}

bool CModScript::ParseResources(CString &line, StringResourceDll &ResDLL, CString &errMsg)
{
	CString macro;
	CString type;
	CString resource;
	bool bString;

	errMsg.Empty();
	while (true)
	{
		if (line.GetLength() < 19)	// "i=GENERATESTRRES(t)"
			break;
		int Loc1 = line.Find("RES(");
		if (Loc1 < 0)
			break;

		Loc1 = ReverseFind(line, "RES(") - 11;
		if (Loc1 < 0)
			break;

		macro = line.Mid(Loc1, 14);
		if (macro == "GENERATESTRRES")
		{
			type = "string";
			resource = "stringdata";
			bString = true;
		}
		else if (macro == "GENERATEXMLRES")
		{
			type = "XML";
			resource = "xmldata";
			bString = false;
		}
		else
			break;

		int Loc2 = line.ReverseFind(')');
		if (Loc2 < Loc1)
		{
			errMsg = macro + ": unable to find ')' in '" + line + "'.";
			break;
		}

		int Loc3 = ReverseFind(line, ",", Loc1);
		if (Loc3 < 0)
		{
			Loc3 = line.Find('=');
			if (Loc3 < 0)
			{
				errMsg = macro + ": unable to find ',' or '=' in '" + line + "'.";
				break;
			}
		}

		CString Text;
		if (line[Loc1+15] == '"' && line[Loc2-1] == '"')
			Text = line.Mid(Loc1+16,Loc2-1-Loc1-16);
		else
		{
			Text = line.Mid(Loc1+15,Loc2-Loc1-15).MakeLower();
			bool found = (bString) ? ResourceDataStr.Lookup(Text, Text) : ResourceDataXml.Lookup(Text, Text);
			if (!found)
			{
				errMsg = "unable to find " + resource + " tag with name '" + Text + "'.";
				break;
			}
		}

		int ID = (bString) ? ResDLL.AddStringResource(Text) : ResDLL.AddXMLResource(Text);
		if (ID > 0)
			line.Format("%s%d%s", line.Left(Loc3+1), ID, line.Mid(Loc2+1));
		else
		{
			errMsg = "unable to convert " + type + " resource string to id.";
			break;
		}
	}

	return errMsg.IsEmpty();
}

int CModScript::ReverseFind(CString str, CString searchStr, int iStart)
{
	if (iStart < 0)
		iStart = 0;
	else
		iStart = str.GetLength() - 1 - iStart;

	int loc = str.MakeReverse().Find(searchStr.MakeReverse(), iStart);
	if (loc < 0)
		return loc;
	else
		return (str.GetLength() - 1) - (loc + searchStr.GetLength() - 1);
}

CString CModScript::ConvertSlashes(CString data)
{
	data.Replace('/','\\');
	return data;
}

int CModScript::SplitKeyValue(CStringArray& array)
{
	CString key, value;
	
	for (int i=0;i<array.GetCount();i++)
	{
		int loc1 = array[i].Find('=');
		if (loc1 < 0)
		{
			value.Empty();
		}
		else
		{
			key = array[i].Left(loc1).Trim();
			if (key.IsEmpty())
				return i;
			value = array[i].Mid(loc1+1).Trim();
			if (value.IsEmpty())
				value += '\0';      // += is required, = won't work
			array[i] = key;
		}
		array.InsertAt(++i,value);
	}
	return -1;
}

void CModScript::CreateKeys(CStringArray& buffer, CMapStringToPtr& keys, int iStart, int iStop)
{
	CString key;
	for (int i = iStart; i < iStop; i++)
	{
		key = buffer[i];
		int sep = key.Find('=');
		if (sep >= 0)
			key.Truncate(sep);
		key.Trim().MakeLower();
		void* tmp;
		// If multiple keys exist, only modify the FIRST.
		if (!keys.Lookup(key, tmp))
			keys[key] = (void*)i;
	}
}

/* Not working at the moment.  If it's needed, drop CreateKeys and use SplitKeyValue.
bool CModScript::GetValue(const CString &key, CString &value, const CStringArray &buffer, const CStringArray& keys, int iStart, int iStop)
{
	value.Empty();
	CString lkey = key;
	lkey.MakeLower();
	for (int i=iStart;i<iStop;i++)
	{
		if (lkey == keys[i-iStart])
		{
			value = buffer[i].Mid(loc1+1).Trim();
			break;
		}
	}

	return !value.IsEmpty();
}
*/

void CModScript::SetValue(const CString& key, const CString &value, CStringArray &buffer, CMapStringToPtr& keys, int iStart, int& iStop)
{
	CString lkey = key;
	lkey.MakeLower();

	CString line = key;
	if (!value.IsEmpty())
	{
		if (value[0] == '\0')
			line.Empty();
		else
			line += " = " + value;
	}
	void* i;
	if (keys.Lookup(lkey, i))
	{
		if (line.IsEmpty())
		{
			buffer.RemoveAt((int)i);
			iStop--;
			keys.RemoveKey(lkey);
			CString rKey;
			void* rValue;
			POSITION pos = keys.GetStartPosition();
			while (pos != NULL)
			{
				keys.GetNextAssoc(pos, rKey, rValue);
				if ((int)rValue > (int)i)
					keys[rKey] = (void*)((int)rValue - 1);
			}
		}
		else
			buffer[(int)i] = line;
	}
	else if (!line.IsEmpty())
		buffer.InsertAt(iStop++, line);
}

void CModScript::SetValue(const CString& key, const CString &value, CStringArray &buffer, int iStart, int& iStop)
{
	CString skey, lkey;
	lkey = key;
	lkey.MakeLower();
	CString line = key;
	if (!value.IsEmpty())
	{
		if (value[0] == '\0')
			line.Empty();
		else
			line += " = " + value;
	}
	for (int i = iStart; i < iStop; i++)
	{
		skey = buffer[i];
		int sep = skey.Find('=');
		if (sep >= 0)
			skey.Truncate(sep);
		skey.Trim().MakeLower();
		if (skey == lkey)
		{
			if (line.IsEmpty())
			{
				buffer.RemoveAt(i);
				iStop--;
			}
			else
				buffer[i] = line;
			return;
		}
	}
	if (!line.IsEmpty())
		buffer.InsertAt(iStop++, line);
}

bool CModScript::AddFileToModify(MSData &data, CString relativeFilePath)
{
	CString lowerFilePath = relativeFilePath;
	lowerFilePath.MakeLower();
	if (lowerFilePath == "restart.fl" || lowerFilePath == "singleplayer\\restart.fl")
	{
		data.FileToModify = theDlg->GetSavedGameDir() + "\\" + relativeFilePath;
		data.subType = MSData::SubType::Restart;
		bModifiesRestart = true;
	}
	else if (lowerFilePath.Left(13) == "singleplayer\\")
	{
		data.FileToModify = theDlg->GetSavedGameDir() + relativeFilePath.Mid(12);
		data.subType = MSData::SubType::SaveGame;
	}
	else
	{
		data.FileToModify = theDlg->Directory + relativeFilePath;
		if (lowerFilePath.Left(11) == "data\\cache\\")
		{
			if (lowerFilePath.Left(12 + ScriptDirTitle.GetLength()).CompareNoCase("DATA\\cache\\" + ScriptDirTitle + "\\") == 0)
				data.subType = MSData::SubType::Cache;
			else
				LOGERROR("cache files must be stored in 'DATA\\cache\\" + ScriptDirTitle + "'.");
		}
		else if (!bModifiesFLIni && lowerFilePath == "exe\\freelancer.ini")
		{
			bModifiesFLIni = true;
		}
	}

	return true;
}

CString CModScript::GetBackupName(const MSData& data)
{
	CString backup = BackupDir;
	int strip;
	if (data.subType == MSData::SubType::Restart || data.subType == MSData::SubType::SaveGame)
		strip = theDlg->GetSavedGameDir().GetLength() - 13; // keep SinglePlayer
	else
		strip = theDlg->Directory.GetLength() - 1;
	backup += data.FileToModify.Mid(strip);
	return backup;
}
