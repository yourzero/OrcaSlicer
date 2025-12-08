/**
 * AI Suggestions Dialog
 *
 * Dialog window for displaying AI suggestions and manual analysis triggers.
 *
 * Part of the OrcaSlicer AI Plugin Project
 */

#pragma once

#include "SuggestionPanel.hpp"
#include "PluginAPI.hpp"
#include <wx/dialog.h>
#include <wx/button.h>
#include <wx/choice.h>
#include <wx/stattext.h>
#include <wx/sizer.h>

namespace OrcaPlugin {

/**
 * Dialog for AI suggestions and manual analysis controls
 */
class AISuggestionsDialog : public wxDialog {
public:
    AISuggestionsDialog(wxWindow* parent);
    virtual ~AISuggestionsDialog();

    /**
     * Update the suggestions displayed in the panel
     */
    void updateSuggestions(const std::vector<PluginSuggestion>& suggestions);

    /**
     * Clear all suggestions
     */
    void clearSuggestions();

    /**
     * Get the suggestion panel
     */
    SuggestionPanel* getSuggestionPanel() { return m_suggestion_panel; }

private:
    void createUI();
    void bindEvents();

    // Event handlers for manual triggers
    void onAnalyzeModel(wxCommandEvent& event);
    void onAnalyzeSettings(wxCommandEvent& event);
    void onRunFullAnalysis(wxCommandEvent& event);
    void onClearSuggestions(wxCommandEvent& event);
    void onClose(wxCommandEvent& event);

    // UI Components
    SuggestionPanel* m_suggestion_panel = nullptr;
    wxChoice* m_goal_choice = nullptr;
    wxButton* m_analyze_model_btn = nullptr;
    wxButton* m_analyze_settings_btn = nullptr;
    wxButton* m_full_analysis_btn = nullptr;
    wxButton* m_clear_btn = nullptr;
    wxButton* m_close_btn = nullptr;
    wxStaticText* m_status_text = nullptr;
};

} // namespace OrcaPlugin
