; Inno Setup script: produces dist\Inkling-Setup.exe from dist\Inkling
#define AppVersion "1.3.0"
; x64 or arm64 (iscc /DArch=arm64)
#ifndef Arch
  #define Arch "x64"
#endif

[Setup]
AppId={{6C1C5B0E-8D9B-4B8E-9A61-3E3B2A1F7A10}
AppName=Inkling
AppVersion={#AppVersion}
AppPublisher=Inkling
DefaultDirName={autopf}\Inkling
DefaultGroupName=Inkling
OutputDir=..\..\dist
#if Arch == "arm64"
OutputBaseFilename=Inkling-Setup-{#AppVersion}-arm64
ArchitecturesAllowed=arm64
ArchitecturesInstallIn64BitMode=arm64
#else
OutputBaseFilename=Inkling-Setup-{#AppVersion}
SetupIconFile=inkling.ico
UninstallDisplayIcon={app}\inkling.exe
Compression=lzma2/max
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
#endif
MinVersion=10.0
PrivilegesRequiredOverridesAllowed=dialog
ChangesAssociations=yes
WizardStyle=modern
ShowLanguageDialog=auto

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "pt"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"
Name: "de"; MessagesFile: "compiler:Languages\German.isl"
Name: "it"; MessagesFile: "compiler:Languages\Italian.isl"

[CustomMessages]
en.AssocTask=Make Inkling the default app for .txt and .md files (opens Windows Settings)
es.AssocTask=Usar Inkling como aplicación predeterminada para .txt y .md (abre la Configuración de Windows)
pt.AssocTask=Usar o Inkling como aplicativo padrão para .txt e .md (abre as Configurações do Windows)
fr.AssocTask=Faire d'Inkling l'application par défaut des fichiers .txt et .md (ouvre les Paramètres Windows)
de.AssocTask=Inkling als Standard-App für .txt- und .md-Dateien festlegen (öffnet die Windows-Einstellungen)
it.AssocTask=Usa Inkling come app predefinita per i file .txt e .md (apre Impostazioni di Windows)
en.ShellNewTask=Add "Markdown document" to the New menu of File Explorer
es.ShellNewTask=Añadir «Documento Markdown» al menú Nuevo del Explorador de archivos
pt.ShellNewTask=Adicionar “Documento Markdown” ao menu Novo do Explorador de Arquivos
fr.ShellNewTask=Ajouter « Document Markdown » au menu Nouveau de l'Explorateur de fichiers
de.ShellNewTask=„Markdown-Dokument“ zum Menü „Neu“ des Datei-Explorers hinzufügen
it.ShellNewTask=Aggiungi «Documento Markdown» al menu Nuovo di Esplora file
en.MarkdownDoc=Markdown document
es.MarkdownDoc=Documento Markdown
pt.MarkdownDoc=Documento Markdown
fr.MarkdownDoc=Document Markdown
de.MarkdownDoc=Markdown-Dokument
it.MarkdownDoc=Documento Markdown
en.TextDoc=Text document
es.TextDoc=Documento de texto
pt.TextDoc=Documento de texto
fr.TextDoc=Document texte
de.TextDoc=Textdokument
it.TextDoc=Documento di testo
en.AppDescription=Fast, tabbed notepad that never loses what you write
es.AppDescription=Bloc de notas rápido, con pestañas, que nunca pierde lo que escribes
pt.AppDescription=Bloco de notas rápido, com abas, que nunca perde o que você escreve
fr.AppDescription=Bloc-notes rapide, à onglets, qui ne perd jamais ce que vous écrivez
de.AppDescription=Schneller Notizblock mit Tabs, der nie verliert, was Sie schreiben
it.AppDescription=Blocco note veloce, a schede, che non perde mai quello che scrivi

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked
Name: "assoc"; Description: "{cm:AssocTask}"; Flags: unchecked
Name: "shellnew"; Description: "{cm:ShellNewTask}"

[Files]
Source: "..\..\dist\Inkling\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion

[Icons]
Name: "{group}\Inkling"; Filename: "{app}\inkling.exe"
Name: "{autodesktop}\Inkling"; Filename: "{app}\inkling.exe"; Tasks: desktopicon

[Registry]
; File types Inkling can open: plain text and Markdown.
Root: HKA; Subkey: "Software\Classes\Inkling.Document"; ValueType: string; ValueData: "{cm:TextDoc}"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\Inkling.Document\DefaultIcon"; ValueType: string; ValueData: "{app}\inkling.exe,0"
Root: HKA; Subkey: "Software\Classes\Inkling.Document\shell\open\command"; ValueType: string; ValueData: """{app}\inkling.exe"" ""%1"""
Root: HKA; Subkey: "Software\Classes\Inkling.Markdown"; ValueType: string; ValueData: "{cm:MarkdownDoc}"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\Inkling.Markdown\DefaultIcon"; ValueType: string; ValueData: "{app}\inkling.exe,0"
Root: HKA; Subkey: "Software\Classes\Inkling.Markdown\shell\open\command"; ValueType: string; ValueData: """{app}\inkling.exe"" ""%1"""
Root: HKA; Subkey: "Software\Classes\Applications\inkling.exe\SupportedTypes"; ValueType: string; ValueName: ".txt"; ValueData: ""; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\Applications\inkling.exe\SupportedTypes"; ValueType: string; ValueName: ".md"; ValueData: ""
Root: HKA; Subkey: "Software\Classes\Applications\inkling.exe\SupportedTypes"; ValueType: string; ValueName: ".markdown"; ValueData: ""

; "Open with" lists Inkling for these types.
Root: HKA; Subkey: "Software\Classes\.txt\OpenWithProgids"; ValueType: string; ValueName: "Inkling.Document"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.md\OpenWithProgids"; ValueType: string; ValueName: "Inkling.Markdown"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.markdown\OpenWithProgids"; ValueType: string; ValueName: "Inkling.Markdown"; ValueData: ""; Flags: uninsdeletevalue
; Older versions registered .md under Inkling.Document.
Root: HKA; Subkey: "Software\Classes\.md\OpenWithProgids"; ValueType: none; ValueName: "Inkling.Document"; Flags: deletevalue

; Settings > Apps > Default apps lists Inkling, so it can be chosen there.
Root: HKA; Subkey: "Software\Inkling"; Flags: uninsdeletekeyifempty
Root: HKA; Subkey: "Software\Inkling\Capabilities"; ValueType: string; ValueName: "ApplicationName"; ValueData: "Inkling"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Inkling\Capabilities"; ValueType: string; ValueName: "ApplicationDescription"; ValueData: "{cm:AppDescription}"
Root: HKA; Subkey: "Software\Inkling\Capabilities"; ValueType: string; ValueName: "ApplicationIcon"; ValueData: "{app}\inkling.exe,0"
Root: HKA; Subkey: "Software\Inkling\Capabilities\FileAssociations"; ValueType: string; ValueName: ".txt"; ValueData: "Inkling.Document"
Root: HKA; Subkey: "Software\Inkling\Capabilities\FileAssociations"; ValueType: string; ValueName: ".md"; ValueData: "Inkling.Markdown"
Root: HKA; Subkey: "Software\Inkling\Capabilities\FileAssociations"; ValueType: string; ValueName: ".markdown"; ValueData: "Inkling.Markdown"
Root: HKA; Subkey: "Software\RegisteredApplications"; ValueType: string; ValueName: "Inkling"; ValueData: "Software\Inkling\Capabilities"; Flags: uninsdeletevalue

; New > Markdown document. Explorer only offers it for an extension with a
; file type, so .md gets ours when it has none (removed again on uninstall,
; see [Code]); another program's type is left alone.
Root: HKA; Subkey: "Software\Classes\.md"; ValueType: string; ValueName: ""; ValueData: "Inkling.Markdown"; Flags: createvalueifdoesntexist; Tasks: shellnew
Root: HKA; Subkey: "Software\Classes\.md\ShellNew"; ValueType: string; ValueName: "NullFile"; ValueData: ""; Flags: uninsdeletekey; Tasks: shellnew
Root: HKA; Subkey: "Software\Classes\.md\Inkling.Markdown\ShellNew"; ValueType: string; ValueName: "NullFile"; ValueData: ""; Flags: uninsdeletekey; Tasks: shellnew

[Run]
; Windows only lets the user pick the default app: open Inkling's page in Settings.
Filename: "ms-settings:defaultapps?registeredAppMachine=Inkling"; Flags: shellexec nowait skipifsilent; Tasks: assoc; Check: IsAdminInstallMode
Filename: "ms-settings:defaultapps?registeredAppUser=Inkling"; Flags: shellexec nowait skipifsilent; Tasks: assoc; Check: not IsAdminInstallMode
Filename: "{app}\inkling.exe"; Description: "{cm:LaunchProgram,Inkling}"; Flags: nowait postinstall skipifsilent
; Updates started from Inkling (/update=1) open it again when they are done.
Filename: "{app}\inkling.exe"; Flags: nowait runasoriginaluser; Check: IsUpdate

[Code]
function IsUpdate: Boolean;
begin
  Result := ExpandConstant('{param:update|0}') = '1';
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Current: String;
begin
  if CurUninstallStep = usPostUninstall then
  begin
    if RegQueryStringValue(HKA, 'Software\Classes\.md', '', Current) and (Current = 'Inkling.Markdown') then
      RegDeleteValue(HKA, 'Software\Classes\.md', '');
    RegDeleteKeyIfEmpty(HKA, 'Software\Classes\.md\OpenWithProgids');
    RegDeleteKeyIfEmpty(HKA, 'Software\Classes\.md');
    RegDeleteKeyIfEmpty(HKA, 'Software\Classes\.txt\OpenWithProgids');
    RegDeleteKeyIfEmpty(HKA, 'Software\Classes\.markdown\OpenWithProgids');
    RegDeleteKeyIfEmpty(HKA, 'Software\Classes\.markdown');
  end;
end;
