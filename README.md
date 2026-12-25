# Freelancer Mod Manager

This is the complete and original source code of the work-in-progress [Freelancer Mod Manager v2.0e](https://www.moddb.com/games/freelancer/downloads/freelancer-mod-manager-20e). Version 2.0e was created by [adoxa](https://github.com/adoxa) as an expansion of [Crazy](https://github.com/CrazyOrange)'s version 1.5 beta 1. Unfortunately, v2.0e was never finalized as its development came to a halt in 2014 without a definitive release. This repository restores [adoxa](https://github.com/adoxa)'s latest snapshot of v2.0e to a compilable state. v2.0e was originally built using Visual Studio 2010, but it was adapted in this repository to work with Visual Studio 2022 and newer.

## Version history

Freelancer Mod Manager was partially developed under source control after v1.4 beta 4.
Although the history is long gone, source code snapshots of v2.0e, v.1.5 beta 1, and v1.4 beta 4 are fortunately still available.
None of these compiled out of the box, so they were modified to be compilable again.
The provided source code of v2.0e was missing UnRAR and [libcurl](https://github.com/curl/curl), thus suitable versions of these libraries were re-added, albeit not the original versions.

| Version      | Source code   | Build tool    | Maintainer    |
| ------------ | ------------- | ------------- | ------------- |
| v2.0e        | [v2.0e tag](https://github.com/BC46/FLModManager/tree/v2.0e) | Visual Studio 2010 SP1  | [adoxa (Jason Hood)](https://github.com/adoxa) |
| v.1.5 beta 1 | [v1.5-beta-1 tag](https://github.com/BC46/FLModManager/tree/v1.5-beta-1) | Visual Studio 2010 SP1  | [Crazy (Kevin Köllner)](https://github.com/CrazyOrange) |
| v.1.4 beta 4  | [v1.4-beta-4 tag](https://github.com/BC46/FLModManager/tree/v1.4-beta-4) | Visual Studio .NET 2003 SP1  | [IGx89 (Matthew Lieder)](https://github.com/igx89) |

Thanks [adoxa](https://github.com/adoxa) for preserving and sharing the source code of these Freelancer Mod Manager versions.

## Build instructions

To build the Freelancer Mod Manager version in this repository, Visual Studio 2022 or newer is required.

The following Visual Studio components must be installed:
- C++ MFC for latest v143 build tools (x86 & x64)
- Windows 10 SDK

Open `FLModManager.sln` in Visual Studio 2022 or newer and choose either the `Release` or `Debug` configuration.
Next, make sure the `Win32` solution platform is selected and then build the solution.
This will produce the `FLInstaller.exe` file in `FLInstaller/Release` or `FLInstaller/Debug` depending on the selected configuration.

Compiling for the `x64` solution platform is not possible at this time due to dependencies on legacy MFC code.

The application runs with the current user's permissions and stores its settings under `HKEY_CURRENT_USER`. Existing settings in `HKEY_LOCAL_MACHINE` are read for compatibility. Mod activation still modifies files in the Freelancer installation, so the current user must have write access to that directory.

## License

FLInstaller, the main project of Freelancer Mod Manager, is licensed under the [GNU General Public License version 2](https://opensource.org/license/gpl-2.0).
Other code in this repository comes with various licenses.
See the [LICENSE](LICENSE) file for more information.
