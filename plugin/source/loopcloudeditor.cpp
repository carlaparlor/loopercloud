#include "loopcloudeditor.h"
#include "loopcloudcontroller.h"
#include "loopcloudparamids.h"

#include "vstgui/vstgui.h"
#include "vstgui/lib/controls/cbuttons.h"
#include "vstgui/lib/controls/ctextedit.h"
#include "vstgui/lib/controls/ctextlabel.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace VSTGUI;

namespace
{
constexpr CCoord kWidth = 680;
constexpr CCoord kHeight = 540;

enum ControlTag
{
	kTagSearchEdit = 100,
	kTagSearchButton,
	kTagList,
	kTagPrev,
	kTagNext,
	kTagPlay,
	kTagDownload,
	kTagOpenBridge,
	kTagRefresh,
	kTagVolMinus,
	kTagVolPlus,
	kTagPanMinus,
	kTagPanPlus,
	kTagRateMinus,
	kTagRatePlus,
	kTagLoop
};

CTextLabel* makeLabel (CRect rect, const char* text, CFontRef font, CColor color)
{
	auto* label = new CTextLabel (rect, UTF8StringPtr (text), nullptr, 0);
	label->setFont (font);
	label->setFontColor (color);
	label->setHoriAlign (kLeftText);
	return label;
}

CTextButton* makeButton (CRect rect, IControlListener* listener, int32_t tag, const char* title)
{
	auto* button = new CTextButton (rect, listener, tag, UTF8StringPtr (title), CTextButton::kKickStyle);
	button->setFont (kNormalFontSmall);
	return button;
}

void openUrlInBrowser (const char* url)
{
	std::string command;
#if SMTG_OS_WINDOWS
	command = std::string ("start \"\" ") + url;
#elif SMTG_OS_MACOS
	command = std::string ("open ") + url;
#else
	command = std::string ("xdg-open ") + url + " >/dev/null 2>&1 &";
#endif
	std::system (command.c_str());
}
} // namespace

namespace Steinberg {
namespace Vst {

void LooperCloudEditor::ListDrawer::drawRow (CDrawContext* context, CRect size, Row row)
{
	if (!items || row.getIndex() < 0 || static_cast<size_t> (row.getIndex()) >= items->size())
		return;
	const BridgeItem& item = (*items)[static_cast<size_t> (row.getIndex())];
	context->setFont (kNormalFontSmall);
	if (row.isSelected())
	{
		context->setFillColor (CColor (48, 64, 96, 255));
		context->drawRect (size, CDrawStyle::kDrawFilled);
	}
	context->setFontColor (kWhiteCColor);
	std::string meta;
	if (!item.bpm.empty())
		meta += item.bpm + " BPM  ";
	if (!item.key.empty())
		meta += "Key " + item.key + "  ";
	if (!item.genre.empty())
		meta += item.genre + "  ";
	if (!item.author.empty())
		meta += "by " + item.author;
	context->drawString (UTF8StringPtr (item.title.c_str()),
	                     CRect (size.left + 8, size.top + 2, size.right - 8, size.top + 22));
	context->setFontColor (CColor (160, 172, 192, 255));
	context->drawString (UTF8StringPtr (meta.c_str()),
	                     CRect (size.left + 8, size.top + 22, size.right - 8, size.bottom - 2));
	if (item.cached)
	{
		context->setFontColor (CColor (126, 226, 168, 255));
		context->drawString ("IN LIBRARY", CRect (size.right - 96, size.top + 4, size.right - 8, size.top + 22));
	}
}

void LooperCloudEditor::ListDrawer::drawBackground (CDrawContext* context, CRect size)
{
	context->setFillColor (CColor (18, 21, 28, 255));
	context->drawRect (size, CDrawStyle::kDrawFilled);
}

LooperCloudEditor::LooperCloudEditor (LooperCloudController* controller)
	: VSTGUIEditor (controller, nullptr), controller (controller)
{
}

LooperCloudEditor::~LooperCloudEditor ()
{
}

bool PLUGIN_API LooperCloudEditor::open (void* parent, const PlatformType& platformType)
{
	frame = new CFrame (CRect (0, 0, kWidth, kHeight), this);
	frame->setTransparency (true);
	buildUi ();
	if (!frame->open (parent, platformType))
	{
		frame->forget ();
		frame = nullptr;
		return false;
	}
	refreshStatus ();
	loadLibrary ();
	return true;
}

void PLUGIN_API LooperCloudEditor::close ()
{
	if (frame)
	{
		frame->close ();
		frame = nullptr;
	}
}

void LooperCloudEditor::buildUi ()
{
	auto* title = makeLabel (CRect (14, 8, 320, 32), "LooperCloud — Looperman in your DAW", kNormalFontBig,
	                         CColor (255, 179, 0, 255));
	frame->addView (title);

	statusLabel = makeLabel (CRect (14, 34, kWidth - 14, 52), "", kNormalFontSmaller,
	                         CColor (154, 167, 189, 255));
	frame->addView (statusLabel);

	// Search row
	searchEdit = new CTextEdit (CRect (14, 58, 430, 84), this, kTagSearchEdit,
	                            UTF8StringPtr ("search loops… e.g. boom bap drums"), nullptr, 0);
	searchEdit->setFont (kNormalFontSmall);
	frame->addView (searchEdit);
	frame->addView (makeButton (CRect (438, 58, 560, 84), this, kTagSearchButton, "Search"));
	frame->addView (makeButton (CRect (568, 58, 666, 84), this, kTagOpenBridge, "Open Bridge"));

	nowLabel = makeLabel (CRect (14, 92, kWidth - 14, 112), "Now: —", kNormalFontSmall, kWhiteCColor);
	frame->addView (nowLabel);

	// Sample list
	listControl = new CListControl (CRect (14, 116, kWidth - 14, 372), this, kTagList);
	listControl->setDrawer (&drawer);
	listControl->setConfigurator (&configurator);
	listControl->setMin (0.f);
	listControl->setMax (0.f);
	frame->addView (listControl);

	// Transport row
	frame->addView (makeButton (CRect (14, 380, 110, 410), this, kTagPrev, "◀ Prev"));
	frame->addView (makeButton (CRect (118, 380, 214, 410), this, kTagNext, "Next ▶"));
	frame->addView (makeButton (CRect (222, 380, 330, 410), this, kTagPlay, "▶ Play / Stop"));
	frame->addView (makeButton (CRect (338, 380, 470, 410), this, kTagDownload, "⬇ Download selected"));
	frame->addView (makeButton (CRect (478, 380, 574, 410), this, kTagRefresh, "Refresh Library"));
	frame->addView (makeButton (CRect (582, 380, 666, 410), this, kTagLoop, "Loop: On"));

	// Parameter steppers
	frame->addView (makeLabel (CRect (14, 420, 90, 438), "Volume", kNormalFontSmaller, kWhiteCColor));
	frame->addView (makeButton (CRect (92, 416, 132, 442), this, kTagVolMinus, "−"));
	frame->addView (makeButton (CRect (136, 416, 176, 442), this, kTagVolPlus, "+"));
	frame->addView (makeLabel (CRect (186, 420, 230, 438), "Pan", kNormalFontSmaller, kWhiteCColor));
	frame->addView (makeButton (CRect (234, 416, 274, 442), this, kTagPanMinus, "−"));
	frame->addView (makeButton (CRect (278, 416, 318, 442), this, kTagPanPlus, "+"));
	frame->addView (makeLabel (CRect (328, 420, 360, 438), "Rate", kNormalFontSmaller, kWhiteCColor));
	frame->addView (makeButton (CRect (364, 416, 404, 442), this, kTagRateMinus, "−"));
	frame->addView (makeButton (CRect (408, 416, 448, 442), this, kTagRatePlus, "+"));

	valuesLabel = makeLabel (CRect (14, 452, kWidth - 14, 472), "", kNormalFontSmaller,
	                         CColor (154, 167, 189, 255));
	frame->addView (valuesLabel);

	auto* hint = makeLabel (CRect (14, 482, kWidth - 14, 502),
	                        "MIDI note-on plays the selected loop, note-off stops it. "
	                        "Downloads use your own Looperman session (bridge).",
	                        kNormalFontVerySmall, CColor (120, 132, 152, 255));
	frame->addView (hint);
}

void LooperCloudEditor::refreshStatus ()
{
	auto result = BridgeClient::instance().health ();
	if (!result.ok)
	{
		statusLabel->setText (UTF8String (result.error));
		return;
	}
	std::string text = result.loggedIn ? "Bridge online — logged in. " : "Bridge online — not logged in (previews only). ";
	if (!result.libraryDir.empty())
		text += "Library: " + result.libraryDir;
	statusLabel->setText (UTF8String (text));
}

void LooperCloudEditor::loadLibrary ()
{
	auto result = BridgeClient::instance().library ();
	if (!result.ok)
	{
		statusLabel->setText (UTF8String (result.error));
		return;
	}
	items = std::move (result.items);
	showingLibrary = true;
	drawer.items = &items;
	if (listControl)
	{
		listControl->setMin (0.f);
		listControl->setMax (items.empty() ? 0.f : static_cast<float> (items.size() - 1));
		listControl->recalculateLayout ();
		listControl->invalid ();
	}
	updateLabels ();
}

void LooperCloudEditor::runSearch ()
{
	const std::string query = searchEdit ? std::string (searchEdit->getText().data()) : std::string ();
	auto result = BridgeClient::instance().search (query, "loops");
	if (!result.ok)
	{
		statusLabel->setText (UTF8String (result.error));
		return;
	}
	items = std::move (result.items);
	showingLibrary = false;
	drawer.items = &items;
	if (listControl)
	{
		listControl->setMin (0.f);
		listControl->setMax (items.empty() ? 0.f : static_cast<float> (items.size() - 1));
		listControl->recalculateLayout ();
		listControl->invalid ();
	}
	if (items.empty())
		statusLabel->setText (UTF8String ("No results — try a different keyword."));
	else
		statusLabel->setText (UTF8String (std::to_string (items.size()) + " Looperman results. Double-click to load (downloads first if needed)."));
}

void LooperCloudEditor::selectRow (int32_t row, bool doubleClick)
{
	if (row < 0 || static_cast<size_t> (row) >= items.size())
		return;
	selectedRow = row;
	const BridgeItem& item = items[static_cast<size_t> (row)];
	if (!doubleClick)
		return;
	if (showingLibrary)
	{
		// Map the library row to the processor's track index (files are
		// sorted by filename on both sides).
		const float norm = items.size() <= 1 ? 0.f : static_cast<float> (row) / static_cast<float> (items.size() - 1);
		setParam (kTrackId, norm);
		setParam (kPlayId, 1.f);
	}
	else if (item.cached)
	{
		loadLibrary ();
	}
	else
	{
		std::string error;
		if (BridgeClient::instance().download (item.kind, item.id, error))
		{
			statusLabel->setText (UTF8String ("Downloaded \"" + item.title + "\" — loading it now."));
			loadLibrary ();
			if (selectedRow >= 0)
				selectRow (selectedRow, true);
		}
		else
		{
			statusLabel->setText (UTF8String (error));
		}
	}
	updateLabels ();
}

void LooperCloudEditor::setParam (int32 tag, float normalized)
{
	if (controller)
		controller->setParamNormalized (tag, normalized);
}

float LooperCloudEditor::getParam (int32 tag) const
{
	return controller ? controller->getParamNormalized (tag) : 0.f;
}

void LooperCloudEditor::updateLabels ()
{
	if (nowLabel && selectedRow >= 0 && static_cast<size_t> (selectedRow) < items.size())
	{
		const BridgeItem& item = items[static_cast<size_t> (selectedRow)];
		std::string text = "Now: " + item.title;
		if (!item.bpm.empty())
			text += "  ·  " + item.bpm + " BPM";
		if (!item.key.empty())
			text += "  ·  Key " + item.key;
		if (!item.genre.empty())
			text += "  ·  " + item.genre;
		nowLabel->setText (UTF8String (text));
	}
	if (valuesLabel)
	{
		const float rate = std::pow (2.0, static_cast<double> (getParam (kRateId)) * 2.0 - 1.0);
		char buffer [128];
		std::snprintf (buffer, sizeof (buffer), "Volume %.0f%%   Pan %.0f%%   Rate %.2fx   Loop %s   Track %d/%zu",
		               getParam (kVolumeId) * 100.f,
		               (getParam (kPanId) * 2.f - 1.f) * 100.f,
		               rate, getParam (kLoopId) > 0.5f ? "On" : "Off",
		               selectedRow + 1, items.size());
		valuesLabel->setText (UTF8String (buffer));
	}
}

void LooperCloudEditor::openBridgeUrl ()
{
	openUrlInBrowser ("http://127.0.0.1:8765/");
}

void LooperCloudEditor::valueChanged (CControl* pControl)
{
	const int32_t tag = pControl ? pControl->getTag () : -1;
	switch (tag)
	{
		case kTagSearchButton: runSearch (); break;
		case kTagList: {
			const int32_t row = static_cast<int32_t> (std::lround (pControl->getValue ()));
			const auto now = std::chrono::steady_clock::now ();
			const bool doubleClick = row == lastListRow &&
			                         now - lastListClick < std::chrono::milliseconds (450);
			lastListRow = row;
			lastListClick = now;
			selectRow (row, doubleClick);
		} break;
		case kTagPrev:
			if (selectedRow > 0)
				selectRow (selectedRow - 1, true);
			break;
		case kTagNext:
			if (selectedRow + 1 < static_cast<int32_t> (items.size()))
				selectRow (selectedRow + 1, true);
			break;
		case kTagPlay:
			setParam (kPlayId, getParam (kPlayId) > 0.5f ? 0.f : 1.f);
			updateLabels ();
			break;
		case kTagDownload:
			if (selectedRow >= 0 && static_cast<size_t> (selectedRow) < items.size() && !showingLibrary)
				selectRow (selectedRow, true);
			else
				statusLabel->setText (UTF8String ("Pick an online result first — downloads come from Looperman search results."));
			break;
		case kTagOpenBridge: openBridgeUrl (); break;
		case kTagRefresh: loadLibrary (); break;
		case kTagVolMinus: setParam (kVolumeId, std::max (0.f, getParam (kVolumeId) - 0.05f)); break;
		case kTagVolPlus: setParam (kVolumeId, std::min (1.f, getParam (kVolumeId) + 0.05f)); break;
		case kTagPanMinus: setParam (kPanId, std::max (0.f, getParam (kPanId) - 0.05f)); break;
		case kTagPanPlus: setParam (kPanId, std::min (1.f, getParam (kPanId) + 0.05f)); break;
		case kTagRateMinus: setParam (kRateId, std::max (0.f, getParam (kRateId) - 0.05f)); break;
		case kTagRatePlus: setParam (kRateId, std::min (1.f, getParam (kRateId) + 0.05f)); break;
		case kTagLoop: {
			const bool on = getParam (kLoopId) <= 0.5f;
			setParam (kLoopId, on ? 1.f : 0.f);
			if (auto* button = dynamic_cast<CTextButton*> (pControl))
				button->setTitle (UTF8String (on ? "Loop: On" : "Loop: Off"));
		} break;
		default: break;
	}
}

} // namespace Vst
} // namespace Steinberg
