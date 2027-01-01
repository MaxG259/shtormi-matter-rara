#pragma once
#include "AssetService.h"
#include <ole2.h>
#include <shellapi.h>

namespace rara_ui {
// The host owns the parent window. Register only the editor's child HWND.
class SampleDropTarget final : public IDropTarget {
  std::atomic<ULONG> references_{1};
  rara::AssetService* assets_;
  HWND window_;
  bool acceptsFiles_ = false;

  static FORMATETC fileFormat() {
    return {CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
  }
  SampleDropTarget(HWND window, rara::AssetService& assets)
    : assets_(&assets), window_(window) {}

public:
  static SampleDropTarget* attach(HWND window, rara::AssetService& assets) {
    if (!window || FAILED(OleInitialize(nullptr))) return nullptr;
    auto* target = new (std::nothrow) SampleDropTarget(window, assets);
    if (target && SUCCEEDED(RegisterDragDrop(window, target))) return target;
    if (target) target->Release();
    OleUninitialize();
    return nullptr;
  }
  void detach() {
    assets_ = nullptr;
    RevokeDragDrop(window_);
    OleUninitialize();
    Release();
  }
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
    if (!out) return E_POINTER;
    *out = nullptr;
    if (id != IID_IUnknown && id != IID_IDropTarget) return E_NOINTERFACE;
    *out = static_cast<IDropTarget*>(this);
    AddRef();
    return S_OK;
  }
  ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }
  ULONG STDMETHODCALLTYPE Release() override {
    const auto remaining = --references_;
    if (!remaining) delete this;
    return remaining;
  }
  HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* data, DWORD keys, POINTL point, DWORD* effect) override {
    auto format = fileFormat();
    acceptsFiles_ = data && data->QueryGetData(&format) == S_OK;
    return DragOver(keys, point, effect);
  }
  HRESULT STDMETHODCALLTYPE DragOver(DWORD, POINTL, DWORD* effect) override {
    if (!effect) return E_POINTER;
    *effect = assets_ && acceptsFiles_ ? (*effect & DROPEFFECT_COPY) : DROPEFFECT_NONE;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE DragLeave() override {
    acceptsFiles_ = false;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE Drop(IDataObject* data, DWORD, POINTL, DWORD* effect) override {
    if (!effect) return E_POINTER;
    const bool copy = (*effect & DROPEFFECT_COPY) != 0;
    *effect = DROPEFFECT_NONE;
    acceptsFiles_ = false;
    if (!data || !assets_ || !copy) return S_OK;
    auto format = fileFormat();
    STGMEDIUM medium{};
    if (FAILED(data->GetData(&format, &medium))) return S_OK;
    // GetData can pump messages, including editor close. Copy the path before
    // releasing the storage supplied by the source.
    try {
      if (assets_ && medium.tymed == TYMED_HGLOBAL && medium.hGlobal) {
        auto files = reinterpret_cast<HDROP>(medium.hGlobal);
        const UINT length = DragQueryFileW(files, 0, nullptr, 0);
        if (length && length < 32768 && DragQueryFileW(files, 0xffffffff, nullptr, 0) == 1) {
          std::vector<wchar_t> path(length + 1);
          if (DragQueryFileW(files, 0, path.data(), length + 1) == length) {
            assets_->submit(std::filesystem::path(path.data()));
            *effect = DROPEFFECT_COPY;
          }
        }
      }
    } catch (...) {
      ReleaseStgMedium(&medium);
      return E_FAIL;
    }
    ReleaseStgMedium(&medium);
    return S_OK;
  }
};
}
