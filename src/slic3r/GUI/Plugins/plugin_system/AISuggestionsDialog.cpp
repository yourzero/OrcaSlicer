/**
 * AI Suggestions Dialog Implementation
 *
 * Part of the OrcaSlicer AI Plugin Project
 */

#include "AISuggestionsDialog.hpp"
#include "OrcaSlicerHooks.hpp"

#include <wx/statline.h>
#include <wx/app.h>
#include <boost/log/trivial.hpp>

#include "slic3r/GUI/I18N.hpp"

namespace OrcaPlugin {

AISuggestionsDialog::AISuggestionsDialog(wxWindow* parent)
    : wxDialog(parent, wxID_ANY, "AI Print Suggestions",
               wxDefaultPosition, wxSize(550, 600),
               wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX)
{
    createUI();
    bindEvents();

    // Register for suggestion updates
    OrcaSlicerIntegration::instance().setSuggestionCallback(
        [this](const std::vector<PluginSuggestion>& suggestions) {
            // Must call on main thread
            wxTheApp->CallAfter([this, suggestions]() {
                updateSuggestions(suggestions);
            });
        }
    );

    // Load initial suggestions
    auto suggestions = OrcaSlicerIntegration::instance().getSuggestions();
    updateSuggestions(suggestions);

    Centre();
}

AISuggestionsDialog::~AISuggestionsDialog()
{
    OrcaSlicerIntegration::instance().clearSuggestionCallback();
}

void AISuggestionsDialog::createUI()
{
    auto* main_sizer = new wxBoxSizer(wxVERTICAL);

    // Header section
    auto* header_panel = new wxPanel(this, wxID_ANY);
    header_panel->SetBackgroundColour(wxColour(40, 44, 52));
    auto* header_sizer = new wxBoxSizer(wxVERTICAL);

    auto* title = new wxStaticText(header_panel, wxID_ANY, "AI Print Optimization");
    title->SetForegroundColour(*wxWHITE);
    auto title_font = title->GetFont();
    title_font.SetPointSize(title_font.GetPointSize() + 4);
    title_font.SetWeight(wxFONTWEIGHT_BOLD);
    title->SetFont(title_font);

    auto* subtitle = new wxStaticText(header_panel, wxID_ANY,
        "Get intelligent suggestions to optimize your prints");
    subtitle->SetForegroundColour(wxColour(180, 180, 180));

    header_sizer->Add(title, 0, wxALL, 15);
    header_sizer->Add(subtitle, 0, wxLEFT | wxRIGHT | wxBOTTOM, 15);
    header_panel->SetSizer(header_sizer);

    main_sizer->Add(header_panel, 0, wxEXPAND);

    // Manual triggers section
    auto* triggers_box = new wxStaticBoxSizer(wxVERTICAL, this, "Manual Analysis");

    // Goal selection row
    auto* goal_sizer = new wxBoxSizer(wxHORIZONTAL);
    auto* goal_label = new wxStaticText(this, wxID_ANY, "Optimization Goal:");
    m_goal_choice = new wxChoice(this, wxID_ANY);
    m_goal_choice->Append("Quality");
    m_goal_choice->Append("Speed");
    m_goal_choice->Append("Strength");
    m_goal_choice->Append("Material Saving");
    m_goal_choice->SetSelection(0);

    goal_sizer->Add(goal_label, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);
    goal_sizer->Add(m_goal_choice, 1, wxEXPAND);
    triggers_box->Add(goal_sizer, 0, wxEXPAND | wxALL, 10);

    // Buttons row
    auto* buttons_sizer = new wxBoxSizer(wxHORIZONTAL);

    m_analyze_model_btn = new wxButton(this, wxID_ANY, "Analyze Model");
    m_analyze_model_btn->SetToolTip("Analyze loaded models for printability issues");

    m_analyze_settings_btn = new wxButton(this, wxID_ANY, "Analyze Settings");
    m_analyze_settings_btn->SetToolTip("Analyze current print settings");

    m_full_analysis_btn = new wxButton(this, wxID_ANY, "Full Analysis");
    m_full_analysis_btn->SetBackgroundColour(wxColour(0, 120, 212));
    m_full_analysis_btn->SetForegroundColour(*wxWHITE);
    m_full_analysis_btn->SetToolTip("Run complete analysis with selected goal");

    buttons_sizer->Add(m_analyze_model_btn, 1, wxEXPAND | wxRIGHT, 5);
    buttons_sizer->Add(m_analyze_settings_btn, 1, wxEXPAND | wxRIGHT, 5);
    buttons_sizer->Add(m_full_analysis_btn, 1, wxEXPAND);

    triggers_box->Add(buttons_sizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10);

    main_sizer->Add(triggers_box, 0, wxEXPAND | wxALL, 10);

    // Status text
    m_status_text = new wxStaticText(this, wxID_ANY, "Ready");
    m_status_text->SetForegroundColour(wxColour(100, 100, 100));
    main_sizer->Add(m_status_text, 0, wxLEFT | wxRIGHT, 15);

    // Suggestion panel
    m_suggestion_panel = new SuggestionPanel(this, wxID_ANY);
    main_sizer->Add(m_suggestion_panel, 1, wxEXPAND | wxALL, 10);

    // Bottom buttons
    auto* bottom_sizer = new wxBoxSizer(wxHORIZONTAL);

    m_clear_btn = new wxButton(this, wxID_ANY, "Clear All");
    m_clear_btn->SetToolTip("Clear all suggestions");

    m_close_btn = new wxButton(this, wxID_CLOSE, "Close");

    bottom_sizer->Add(m_clear_btn, 0, wxRIGHT, 10);
    bottom_sizer->AddStretchSpacer();
    bottom_sizer->Add(m_close_btn, 0);

    main_sizer->Add(new wxStaticLine(this), 0, wxEXPAND | wxLEFT | wxRIGHT, 10);
    main_sizer->Add(bottom_sizer, 0, wxEXPAND | wxALL, 10);

    SetSizer(main_sizer);
}

void AISuggestionsDialog::bindEvents()
{
    m_analyze_model_btn->Bind(wxEVT_BUTTON, &AISuggestionsDialog::onAnalyzeModel, this);
    m_analyze_settings_btn->Bind(wxEVT_BUTTON, &AISuggestionsDialog::onAnalyzeSettings, this);
    m_full_analysis_btn->Bind(wxEVT_BUTTON, &AISuggestionsDialog::onRunFullAnalysis, this);
    m_clear_btn->Bind(wxEVT_BUTTON, &AISuggestionsDialog::onClearSuggestions, this);
    m_close_btn->Bind(wxEVT_BUTTON, &AISuggestionsDialog::onClose, this);
}

void AISuggestionsDialog::updateSuggestions(const std::vector<PluginSuggestion>& suggestions)
{
    m_suggestion_panel->updateSuggestions(suggestions);

    wxString status;
    if (suggestions.empty()) {
        status = "No suggestions - your print looks good!";
    } else {
        int critical = 0, warning = 0, tip = 0;
        for (const auto& s : suggestions) {
            switch (s.severity) {
                case SuggestionSeverity::Critical: critical++; break;
                case SuggestionSeverity::Warning: warning++; break;
                case SuggestionSeverity::Tip: tip++; break;
                default: break;
            }
        }
        status = wxString::Format("%d suggestion(s): %d critical, %d warnings, %d tips",
            (int)suggestions.size(), critical, warning, tip);
    }
    m_status_text->SetLabel(status);
}

void AISuggestionsDialog::clearSuggestions()
{
    m_suggestion_panel->clearSuggestions();
    m_status_text->SetLabel("Suggestions cleared");
}

void AISuggestionsDialog::onAnalyzeModel(wxCommandEvent& event)
{
    BOOST_LOG_TRIVIAL(info) << "Manual model analysis requested";
    m_status_text->SetLabel("Analyzing model...");

    // Get goal from choice
    PrintGoal goal = static_cast<PrintGoal>(m_goal_choice->GetSelection());

    // Trigger model analysis through integration
    // Note: This reuses the current context
    auto ctx = OrcaSlicerIntegration::instance().getCurrentContext();
    if (ctx.model_analysis.objects.empty()) {
        m_status_text->SetLabel("No models loaded - please load a model first");
        return;
    }

    OrcaSlicerIntegration::instance().requestAnalysis(goal);
}

void AISuggestionsDialog::onAnalyzeSettings(wxCommandEvent& event)
{
    BOOST_LOG_TRIVIAL(info) << "Manual settings analysis requested";
    m_status_text->SetLabel("Analyzing settings...");

    PrintGoal goal = static_cast<PrintGoal>(m_goal_choice->GetSelection());

    // Create dummy settings change to trigger settings analysis
    PrintSettings settings = OrcaSlicerIntegration::instance().getCurrentContext().current_settings;
    settings.goal = goal;
    OrcaSlicerIntegration::instance().onSettingsChanged(settings);
}

void AISuggestionsDialog::onRunFullAnalysis(wxCommandEvent& event)
{
    BOOST_LOG_TRIVIAL(info) << "Manual full analysis requested";
    m_status_text->SetLabel("Running full analysis...");

    PrintGoal goal = static_cast<PrintGoal>(m_goal_choice->GetSelection());
    OrcaSlicerIntegration::instance().requestAnalysis(goal);
}

void AISuggestionsDialog::onClearSuggestions(wxCommandEvent& event)
{
    OrcaSlicerIntegration::instance().clearSuggestions();
    clearSuggestions();
}

void AISuggestionsDialog::onClose(wxCommandEvent& event)
{
    Hide();
}

} // namespace OrcaPlugin
