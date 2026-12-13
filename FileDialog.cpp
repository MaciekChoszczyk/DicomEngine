#include "FileDialog.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shobjidl.h>

namespace {
    std::optional<std::filesystem::path> showDialog(bool pickFolder) {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        bool shouldUninit = SUCCEEDED(hr);
        if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) {
            return std::nullopt;
        }

        std::optional<std::filesystem::path> result = std::nullopt;
        IFileOpenDialog* pFileOpen = nullptr;

        hr = CoCreateInstance(
            CLSID_FileOpenDialog,
            nullptr,
            CLSCTX_ALL,
            IID_IFileOpenDialog,
            reinterpret_cast<void**>(&pFileOpen)
        );

        if (SUCCEEDED(hr) && pFileOpen) {
            DWORD dwOptions = 0;
            if (SUCCEEDED(pFileOpen->GetOptions(&dwOptions))) {
                dwOptions |= FOS_PATHMUSTEXIST | FOS_FORCEFILESYSTEM;
                if (pickFolder) {
                    dwOptions |= FOS_PICKFOLDERS;
                } else {
                    dwOptions |= FOS_FILEMUSTEXIST;
                }
                pFileOpen->SetOptions(dwOptions);
            }

            if (pickFolder) {
                pFileOpen->SetTitle(L"Select DICOM or JP2 Folder");
            } else {
                pFileOpen->SetTitle(L"Select Medical Volume (.dcm, .nii)");
                const COMDLG_FILTERSPEC fileTypes[] = {
                    { L"Medical Volumes (*.dcm; *.nii)", L"*.dcm;*.nii" },
                    { L"DICOM Files (*.dcm)", L"*.dcm" },
                    { L"NIfTI Files (*.nii)", L"*.nii" },
                    { L"All Files (*.*)", L"*.*" }
                };
                pFileOpen->SetFileTypes(ARRAYSIZE(fileTypes), fileTypes);
            }

            if (SUCCEEDED(pFileOpen->Show(nullptr))) {
                IShellItem* pItem = nullptr;
                if (SUCCEEDED(pFileOpen->GetResult(&pItem)) && pItem) {
                    PWSTR pszFilePath = nullptr;
                    if (SUCCEEDED(pItem->GetDisplayName(SIGDN_FILESYSPATH, &pszFilePath)) && pszFilePath) {
                        result = std::filesystem::path(pszFilePath);
                        CoTaskMemFree(pszFilePath);
                    }
                    pItem->Release();
                }
            }
            pFileOpen->Release();
        }

        if (shouldUninit) {
            CoUninitialize();
        }

        return result;
    }
} // namespace

std::optional<std::filesystem::path> FileDialog::openFolder() {
    return showDialog(true);
}

std::optional<std::filesystem::path> FileDialog::openFile() {
    return showDialog(false);
}