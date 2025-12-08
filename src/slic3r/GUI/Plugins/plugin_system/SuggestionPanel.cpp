/**
 * OrcaSlicer AI Suggestion Panel Implementation
 *
 * Part of the OrcaSlicer AI Plugin Project
 */

#include "SuggestionPanel.hpp"

#include <wx/statline.h>
#include <algorithm>

#include "slic3r/GUI/I18N.hpp"

namespace OrcaPlugin {

// =============================================================================
// SuggestionPanel Implementation
// =============================================================================

SuggestionPanel::SuggestionPanel(wxWindow* parent, wxWindowID id)
    : wxPanel(parent, id)
{
    createUI();
}

SuggestionPanel::~SuggestionPanel()
{
    clearSuggestions();
}

void SuggestionPanel::createUI()
{
    m_main_sizer = new wxBoxSizer(wxVERTICAL);

    // Header
    auto* header_sizer = new wxBoxSizer(wxHORIZONTAL);
    m_header_text = new wxStaticText(this, wxID_ANY, "AI Suggestions");
    auto font = m_header_text->GetFont();
    font.SetWeight(wxFONTWEIGHT_BOLD);
    font.SetPointSize(font.GetPointSize() + 2);
    m_header_text->SetFont(font);
    header_sizer->Add(m_header_text, 1, wxALIGN_CENTER_VERTICAL);

    m_main_sizer->Add(header_sizer, 0, wxEXPAND | wxALL, 10);

    // Separator
    m_main_sizer->Add(new wxStaticLine(this), 0, wxEXPAND | wxLEFT | wxRIGHT, 10);

    // Loading indicator
    m_loading_text = new wxStaticText(this, wxID_ANY, "Analyzing...");
    m_loading_text->SetForegroundColour(wxColour(128, 128, 128));
    m_main_sizer->Add(m_loading_text, 0, wxALL | wxALIGN_CENTER, 20);
    m_loading_text->Hide();

    // Empty state
    m_empty_text = new wxStaticText(this, wxID_ANY, "No suggestions available");
    m_empty_text->SetForegroundColour(wxColour(128, 128, 128));
    m_main_sizer->Add(m_empty_text, 0, wxALL | wxALIGN_CENTER, 20);

    // Scrolled window for suggestions
    m_scroll_window = new wxScrolledWindow(this, wxID_ANY);
    m_scroll_window->SetScrollRate(0, 10);
    m_suggestions_sizer = new wxBoxSizer(wxVERTICAL);
    m_scroll_window->SetSizer(m_suggestions_sizer);

    m_main_sizer->Add(m_scroll_window, 1, wxEXPAND | wxALL, 5);

    SetSizer(m_main_sizer);
    updateVisibility();
}

void SuggestionPanel::updateSuggestions(const std::vector<PluginSuggestion>& suggestions)
{
    // Clear existing panels
    for (auto* panel : m_suggestion_panels) {
        panel->Destroy();
    }
    m_suggestion_panels.clear();
    m_suggestions = suggestions;

    // Create new panels
    for (const auto& suggestion : suggestions) {
        if (suggestion.dismissed) {
            continue;
        }

        auto* item_panel = new SuggestionItemPanel(
            m_scroll_window, suggestion,
            [this](const std::string& id) { onApplyClicked(id); },
            [this](const std::string& id) { onDismissClicked(id); }
        );

        m_suggestions_sizer->Add(item_panel, 0, wxEXPAND | wxALL, 5);
        m_suggestion_panels.push_back(item_panel);
    }

    m_scroll_window->FitInside();
    updateVisibility();
    Layout();
}

void SuggestionPanel::clearSuggestions()
{
    for (auto* panel : m_suggestion_panels) {
        panel->Destroy();
    }
    m_suggestion_panels.clear();
    m_suggestions.clear();
    updateVisibility();
}

int SuggestionPanel::getSuggestionCount() const
{
    return static_cast<int>(m_suggestion_panels.size());
}

bool SuggestionPanel::hasCriticalSuggestions() const
{
    for (const auto& s : m_suggestions) {
        if (s.severity == SuggestionSeverity::Critical && !s.dismissed) {
            return true;
        }
    }
    return false;
}

void SuggestionPanel::setApplyCallback(ApplySuggestionCallback callback)
{
    m_apply_callback = std::move(callback);
}

void SuggestionPanel::setDismissCallback(DismissSuggestionCallback callback)
{
    m_dismiss_callback = std::move(callback);
}

void SuggestionPanel::expandAll()
{
    for (auto* panel : m_suggestion_panels) {
        panel->setExpanded(true);
    }
}

void SuggestionPanel::collapseAll()
{
    for (auto* panel : m_suggestion_panels) {
        panel->setExpanded(false);
    }
}

void SuggestionPanel::setLoading(bool loading)
{
    m_loading = loading;
    updateVisibility();
}

void SuggestionPanel::autoShow(bool enable)
{
    m_auto_show = enable;
    updateVisibility();
}

void SuggestionPanel::onApplyClicked(const std::string& suggestion_id)
{
    if (m_apply_callback) {
        m_apply_callback(suggestion_id);
    }
}

void SuggestionPanel::onDismissClicked(const std::string& suggestion_id)
{
    if (m_dismiss_callback) {
        m_dismiss_callback(suggestion_id);
    }

    // Remove from display
    for (auto it = m_suggestion_panels.begin(); it != m_suggestion_panels.end(); ++it) {
        if ((*it)->getSuggestion().id == suggestion_id) {
            (*it)->Destroy();
            m_suggestion_panels.erase(it);
            break;
        }
    }

    m_scroll_window->FitInside();
    updateVisibility();
    Layout();
}

void SuggestionPanel::updateVisibility()
{
    bool has_suggestions = !m_suggestion_panels.empty();

    m_loading_text->Show(m_loading);
    m_empty_text->Show(!m_loading && !has_suggestions);
    m_scroll_window->Show(!m_loading && has_suggestions);

    if (m_auto_show) {
        Show(m_loading || has_suggestions);
    }
}

wxColour SuggestionPanel::getSeverityColor(SuggestionSeverity severity) const
{
    switch (severity) {
        case SuggestionSeverity::Critical: return wxColour(220, 53, 69);   // Red
        case SuggestionSeverity::Warning:  return wxColour(255, 193, 7);   // Yellow
        case SuggestionSeverity::Tip:      return wxColour(40, 167, 69);   // Green
        case SuggestionSeverity::Info:     return wxColour(23, 162, 184);  // Cyan
        default:                           return wxColour(108, 117, 125); // Gray
    }
}

wxString SuggestionPanel::getSeverityLabel(SuggestionSeverity severity) const
{
    switch (severity) {
        case SuggestionSeverity::Critical: return "CRITICAL";
        case SuggestionSeverity::Warning:  return "WARNING";
        case SuggestionSeverity::Tip:      return "TIP";
        case SuggestionSeverity::Info:     return "INFO";
        default:                           return "INFO";
    }
}

wxString SuggestionPanel::getCategoryLabel(SuggestionCategory category) const
{
    switch (category) {
        case SuggestionCategory::PrintTime:   return "Speed";
        case SuggestionCategory::Quality:     return "Quality";
        case SuggestionCategory::Strength:    return "Strength";
        case SuggestionCategory::Material:    return "Material";
        case SuggestionCategory::Supports:    return "Supports";
        case SuggestionCategory::Reliability: return "Reliability";
        case SuggestionCategory::Temperature: return "Temperature";
        case SuggestionCategory::General:     return "General";
        default:                              return "General";
    }
}

// =============================================================================
// SuggestionItemPanel Implementation
// =============================================================================

SuggestionItemPanel::SuggestionItemPanel(wxWindow* parent, const PluginSuggestion& suggestion,
                                         ApplySuggestionCallback apply_cb,
                                         DismissSuggestionCallback dismiss_cb)
    : wxPanel(parent, wxID_ANY)
    , m_suggestion(suggestion)
    , m_apply_callback(std::move(apply_cb))
    , m_dismiss_callback(std::move(dismiss_cb))
{
    createUI();
}

void SuggestionItemPanel::createUI()
{
    SetBackgroundColour(wxColour(245, 245, 245));

    m_main_sizer = new wxBoxSizer(wxVERTICAL);

    // Header panel
    m_header_panel = new wxPanel(this, wxID_ANY);
    m_header_panel->SetBackgroundColour(GetBackgroundColour());
    auto* header_sizer = new wxBoxSizer(wxHORIZONTAL);

    // Severity badge
    m_severity_badge = new wxStaticText(m_header_panel, wxID_ANY, getSeverityLabel());
    m_severity_badge->SetBackgroundColour(getSeverityColor());
    m_severity_badge->SetForegroundColour(*wxWHITE);
    auto badge_font = m_severity_badge->GetFont();
    badge_font.SetPointSize(badge_font.GetPointSize() - 1);
    badge_font.SetWeight(wxFONTWEIGHT_BOLD);
    m_severity_badge->SetFont(badge_font);

    header_sizer->Add(m_severity_badge, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);

    // Title
    m_title_text = new wxStaticText(m_header_panel, wxID_ANY, m_suggestion.title);
    auto title_font = m_title_text->GetFont();
    title_font.SetWeight(wxFONTWEIGHT_BOLD);
    m_title_text->SetFont(title_font);

    header_sizer->Add(m_title_text, 1, wxALIGN_CENTER_VERTICAL);

    // Expand button
    m_expand_btn = new wxButton(m_header_panel, wxID_ANY, "▼", wxDefaultPosition, wxSize(30, -1));
    m_expand_btn->Bind(wxEVT_BUTTON, &SuggestionItemPanel::onExpandToggle, this);

    header_sizer->Add(m_expand_btn, 0, wxALIGN_CENTER_VERTICAL);

    m_header_panel->SetSizer(header_sizer);
    m_main_sizer->Add(m_header_panel, 0, wxEXPAND | wxALL, 10);

    // Details panel (initially hidden)
    m_details_panel = new wxPanel(this, wxID_ANY);
    m_details_panel->SetBackgroundColour(GetBackgroundColour());
    auto* details_sizer = new wxBoxSizer(wxVERTICAL);

    // Description
    m_description_text = new wxStaticText(m_details_panel, wxID_ANY, m_suggestion.description);
    m_description_text->Wrap(400);
    details_sizer->Add(m_description_text, 0, wxEXPAND | wxBOTTOM, 10);

    // Rationale
    if (!m_suggestion.rationale.empty()) {
        m_rationale_text = new wxStaticText(m_details_panel, wxID_ANY,
            "Rationale: " + m_suggestion.rationale);
        m_rationale_text->SetForegroundColour(wxColour(100, 100, 100));
        m_rationale_text->Wrap(400);
        details_sizer->Add(m_rationale_text, 0, wxEXPAND | wxBOTTOM, 10);
    }

    // Setting changes
    if (!m_suggestion.changes.empty()) {
        auto* changes_text = new wxStaticText(m_details_panel, wxID_ANY, "Proposed changes:");
        auto changes_font = changes_text->GetFont();
        changes_font.SetWeight(wxFONTWEIGHT_BOLD);
        changes_text->SetFont(changes_font);
        details_sizer->Add(changes_text, 0, wxBOTTOM, 5);

        for (const auto& change : m_suggestion.changes) {
            wxString change_str = wxString::Format("  • %s: %s → %s %s",
                change.display_name, change.current_value,
                change.suggested_value, change.unit);
            auto* change_label = new wxStaticText(m_details_panel, wxID_ANY, change_str);
            details_sizer->Add(change_label, 0, wxLEFT, 10);
        }
        details_sizer->AddSpacer(10);
    }

    // Buttons
    auto* button_sizer = new wxBoxSizer(wxHORIZONTAL);

    m_apply_btn = new wxButton(m_details_panel, wxID_ANY, "Apply");
    m_apply_btn->SetBackgroundColour(wxColour(40, 167, 69));
    m_apply_btn->SetForegroundColour(*wxWHITE);
    m_apply_btn->Bind(wxEVT_BUTTON, &SuggestionItemPanel::onApplyClicked, this);

    m_dismiss_btn = new wxButton(m_details_panel, wxID_ANY, "Dismiss");
    m_dismiss_btn->Bind(wxEVT_BUTTON, &SuggestionItemPanel::onDismissClicked, this);

    button_sizer->Add(m_apply_btn, 0, wxRIGHT, 10);
    button_sizer->Add(m_dismiss_btn, 0);

    details_sizer->Add(button_sizer, 0, wxALIGN_RIGHT);

    m_details_panel->SetSizer(details_sizer);
    m_details_panel->Hide();

    m_main_sizer->Add(m_details_panel, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10);

    SetSizer(m_main_sizer);
}

void SuggestionItemPanel::setExpanded(bool expanded)
{
    m_expanded = expanded;
    m_details_panel->Show(expanded);
    m_expand_btn->SetLabel(expanded ? "▲" : "▼");

    GetParent()->Layout();
    if (auto* scroll = dynamic_cast<wxScrolledWindow*>(GetParent())) {
        scroll->FitInside();
    }
}

void SuggestionItemPanel::onExpandToggle(wxCommandEvent& event)
{
    setExpanded(!m_expanded);
}

void SuggestionItemPanel::onApplyClicked(wxCommandEvent& event)
{
    if (m_apply_callback) {
        m_apply_callback(m_suggestion.id);
    }
}

void SuggestionItemPanel::onDismissClicked(wxCommandEvent& event)
{
    if (m_dismiss_callback) {
        m_dismiss_callback(m_suggestion.id);
    }
}

wxColour SuggestionItemPanel::getSeverityColor() const
{
    switch (m_suggestion.severity) {
        case SuggestionSeverity::Critical: return wxColour(220, 53, 69);
        case SuggestionSeverity::Warning:  return wxColour(255, 193, 7);
        case SuggestionSeverity::Tip:      return wxColour(40, 167, 69);
        case SuggestionSeverity::Info:     return wxColour(23, 162, 184);
        default:                           return wxColour(108, 117, 125);
    }
}

wxString SuggestionItemPanel::getSeverityLabel() const
{
    switch (m_suggestion.severity) {
        case SuggestionSeverity::Critical: return " CRITICAL ";
        case SuggestionSeverity::Warning:  return " WARNING ";
        case SuggestionSeverity::Tip:      return " TIP ";
        case SuggestionSeverity::Info:     return " INFO ";
        default:                           return " INFO ";
    }
}

} // namespace OrcaPlugin
