#pragma once

#include "public.sdk/source/vst/vstguieditor.h"
#include "bridgeclient.h"

#include "vstgui/lib/controls/icontrollistener.h"
#include "vstgui/lib/controls/clistcontrol.h"

#include <chrono>
#include <string>
#include <vector>

namespace Steinberg {
namespace Vst {

class LooperCloudController;

// Programmatic VSTGUI editor: no .uidesc file, so the same code builds on
// Windows, macOS and Linux. Shows the local library (or Looperman search
// results from the bridge), transport controls and parameter steppers.
class LooperCloudEditor : public VSTGUIEditor, public VSTGUI::IControlListener
{
public:
	LooperCloudEditor (LooperCloudController* controller);
	~LooperCloudEditor () override;

	bool PLUGIN_API open (void* parent, const VSTGUI::PlatformType& platformType) SMTG_OVERRIDE;
	void PLUGIN_API close () SMTG_OVERRIDE;

	// IControlListener
	void valueChanged (VSTGUI::CControl* pControl) SMTG_OVERRIDE;

private:
	struct ListDrawer : public VSTGUI::IListControlDrawer,
	                    public VSTGUI::NonAtomicReferenceCounted
	{
		const std::vector<BridgeItem>* items {nullptr};
		void drawBackground (VSTGUI::CDrawContext* context, VSTGUI::CRect size) override;
		void drawRow (VSTGUI::CDrawContext* context, VSTGUI::CRect size,
		              VSTGUI::IListControlDrawer::Row row) override;
	};

	void buildUi ();
	void refreshStatus ();
	void loadLibrary ();
	void runSearch ();
	void selectRow (int32_t row, bool doubleClick);
	void setParam (int32 tag, float normalized);
	float getParam (int32 tag) const;
	void updateLabels ();
	void openBridgeUrl ();

	LooperCloudController* controller;
	VSTGUI::CFrame* frame {nullptr};
	VSTGUI::CTextLabel* statusLabel {nullptr};
	VSTGUI::CTextLabel* nowLabel {nullptr};
	VSTGUI::CTextLabel* valuesLabel {nullptr};
	VSTGUI::CTextEdit* searchEdit {nullptr};
	VSTGUI::CListControl* listControl {nullptr};
	ListDrawer drawer;
	VSTGUI::StaticListControlConfigurator configurator {34.f};
	std::vector<BridgeItem> items;
	bool showingLibrary {true};
	int32_t selectedRow {-1};
	std::chrono::steady_clock::time_point lastListClick {};
	int32_t lastListRow {-1};
};

} // namespace Vst
} // namespace Steinberg
