MASUM PC OPTIMIZER - Cloud EXE Build

This package is prepared for Windows 10/11 x64. It contains the GUI C++ source
and a GitHub Actions workflow that builds the EXE on a Windows cloud runner.
No Visual Studio installation is needed on your PC.

Steps:
1. Sign in to github.com and create a new repository.
2. Upload ALL files and folders from this ZIP, including the hidden .github folder.
   Easiest: extract ZIP on your PC, then upload the extracted files using GitHub's
   "Add file" -> "Upload files" page. Make sure .github/workflows/build.yml is included.
3. Open the repository's Actions tab.
4. Select "Build Windows EXE" and click "Run workflow" (or push/upload to main).
5. Wait for the green successful run. Open the run and download the artifact named
   MasumPCOptimizer-Windows10-x64.
6. Extract the downloaded artifact; it contains MasumPCOptimizer.exe.

Note: This environment cannot run a Windows compiler, so this is a cloud-build package,
not a precompiled EXE. GitHub account and internet access are required.
