/**
 * OrcaSlicer AI Suggestion Panel
 *
 * wxWidgets UI panel for displaying AI plugin suggestions to the user.
 *
 * Part of the OrcaSlicer AI Plugin Project
 */

#pragma once

#include "PluginAPI.hpp"
#include <wx/wx.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/button.h>
#include <wx/scrolwin.h>
#include <wx/collpane.h>
#include <vector>
#include <functional>

namespace OrcaPlugin {

// Forward declarations
class SuggestionItemPanel;

/**
 * Callback types for suggestion actions
 */
using ApplySuggestionCallback = std::function<void(const std::string& suggestion_id)>;
using DismissSuggestionCallback = std::function<void(const std::string& suggestion_id)>;

/**
 * Main panel displaying AI suggestions
 */
class SuggestionPanel : public wxPanel {
public:
    SuggestionPanel(wxWindow* parent, wxWindowID id = wxID_ANY);
    virtual ~SuggestionPanel();

    // ==========================================================================
    // Suggestion Management
    // ==========================================================================

    /**
     * Update displayed suggestions
     * @param suggestions New list of suggestions to display
     */
    void updateSuggestions(const std::vector<PluginSuggestion>& suggestions);

    /**
     * Clear all suggestions from display
     */
    void clearSuggestions();

    /**
     * Get number of visible suggestions
     */
    int getSuggestionCount() const;

    /**
     * Check if panel has any critical suggestions
     */
    bool hasCriticalSuggestions() const;

    // ==========================================================================
    // Callbacks
    // ==========================================================================

    /**
     * Set callback for when user clicks "Apply" on a suggestion
     */
    void setApplyCallback(ApplySuggestionCallback callback);

    /**
     * Set callback for when user dismisses a suggestion
     */
    void setDismissCallback(DismissSuggestionCallback callback);

    // ==========================================================================
    // UI State
    // ==========================================================================

    /**
     * Expand all suggestion items
     */
    void expandAll();

    /**
     * Collapse all suggestion items
     */
    void collapseAll();

    /**
     * Set loading state
     */
    void setLoading(bool loading);

    /**
     * Show/hide the panel based on suggestion count
     */
    void autoShow(bool enable);

private:
    void createUI();
    void onApplyClicked(const std::string& suggestion_id);
    void onDismissClicked(const std::string& suggestion_id);
    void updateVisibility();
    wxColour getSeverityColor(SuggestionSeverity severity) const;
    wxString getSeverityLabel(SuggestionSeverity severity) const;
    wxString getCategoryLabel(SuggestionCategory category) const;

    // UI components
    wxBoxSizer* m_main_sizer = nullptr;
    wxStaticText* m_header_text = nullptr;
    wxScrolledWindow* m_scroll_window = nullptr;
    wxBoxSizer* m_suggestions_sizer = nullptr;
    wxStaticText* m_loading_text = nullptr;
    wxStaticText* m_empty_text = nullptr;

    // State
    std::vector<PluginSuggestion> m_suggestions;
    std::vector<SuggestionItemPanel*> m_suggestion_panels;
    bool m_auto_show = true;
    bool m_loading = false;

    // Callbacks
    ApplySuggestionCallback m_apply_callback;
    DismissSuggestionCallback m_dismiss_callback;
};

/**
 * Individual suggestion item panel
 */
class SuggestionItemPanel : public wxPanel {
public:
    SuggestionItemPanel(wxWindow* parent, const PluginSuggestion& suggestion,
                        ApplySuggestionCallback apply_cb,
                        DismissSuggestionCallback dismiss_cb);

    const PluginSuggestion& getSuggestion() const { return m_suggestion; }
    void setExpanded(bool expanded);
    bool isExpanded() const { return m_expanded; }

private:
    void createUI();
    void onExpandToggle(wxCommandEvent& event);
    void onApplyClicked(wxCommandEvent& event);
    void onDismissClicked(wxCommandEvent& event);
    wxColour getSeverityColor() const;
    wxString getSeverityLabel() const;

    PluginSuggestion m_suggestion;
    ApplySuggestionCallback m_apply_callback;
    DismissSuggestionCallback m_dismiss_callback;

    // UI components
    wxBoxSizer* m_main_sizer = nullptr;
    wxPanel* m_header_panel = nullptr;
    wxPanel* m_details_panel = nullptr;
    wxStaticText* m_title_text = nullptr;
    wxStaticText* m_severity_badge = nullptr;
    wxButton* m_expand_btn = nullptr;
    wxStaticText* m_description_text = nullptr;
    wxStaticText* m_rationale_text = nullptr;
    wxButton* m_apply_btn = nullptr;
    wxButton* m_dismiss_btn = nullptr;

    bool m_expanded = false;
};

} // namespace OrcaPlugin
