using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Text;
using System.Threading.Tasks;
using Windows.Storage;
using Windows.UI;
using Windows.UI.Core;
using Windows.UI.Text;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Media;

namespace XboxVmHost
{
    // The list of machines, opened with "Machine: ..." on the main screen. Each machine is an operating system with its own
    // disk, saved state, ISO file, memory, number of CPUs, disk type and screen. One of them is chosen; Start starts that one.
    //
    // A machine has a number. Its files are vmdisk.img (number 1) or VM<number>.img, vmstate-<number>.*, ram-<number>.cfg and
    // so on, as with the three disks VM1 to VM3 of the versions before 1.2.109, so nothing has to be moved.
    // machines.cfg has a line for each machine: number, name and ISO file, separated by tabs.
    public sealed partial class MainPage
    {
        private sealed class Machine
        {
            public int Slot;
            public string Name = "";    // empty: not known yet, "VM2" is shown
            public string Iso = "";
            public string Title { get { return Name.Length > 0 ? Name : "VM" + Slot; } }
        }

        private const int MachinesMax = 99;
        private static readonly string[] OwnCfgs = { "ram.cfg", "cpu.cfg", "smp.cfg", "diskmode.cfg", "screen.cfg", "gpures.cfg" };

        private static string Local(string name) { return Path.Combine(ApplicationData.Current.LocalFolder.Path, name); }
        private static string MachinesCfgPath { get { return Local("machines.cfg"); } }
        private static string DiskPathOf(int slot) { return Local(slot == 1 ? "vmdisk.img" : "VM" + slot + ".img"); }

        // A settings file of the chosen machine. Machine 1 has the files that were there before.
        private static string OwnCfg(string file)
        {
            int s = VmSlot;
            return s == 1 ? Local(file) : OwnCfgOf(file, s);
        }

        private static string OwnCfgOf(string file, int slot)
        {
            return Local(slot == 1 ? file : Path.GetFileNameWithoutExtension(file) + "-" + slot + Path.GetExtension(file));
        }

        // Every machine that has a disk
        private static List<Machine> Machines()
        {
            var list = new List<Machine>();
            try
            {
                if (File.Exists(MachinesCfgPath))
                {
                    foreach (string line in File.ReadAllLines(MachinesCfgPath))
                    {
                        string[] p = line.Split('\t');
                        int n;
                        if (p.Length < 2 || !int.TryParse(p[0], out n) || n < 1 || n > MachinesMax || list.Exists(x => x.Slot == n) || !DiskExists(DiskPathOf(n))) continue;
                        list.Add(new Machine { Slot = n, Name = p[1].Trim(), Iso = p.Length > 2 ? p[2].Trim() : "" });
                    }
                }
            }
            catch { }
            for (int n = 1; n <= MachinesMax; n++)
                if (!list.Exists(x => x.Slot == n) && DiskExists(DiskPathOf(n))) list.Add(new Machine { Slot = n });
            list.Sort((a, b) => a.Slot.CompareTo(b.Slot));
            return list;
        }

        private static void SaveMachines(List<Machine> list)
        {
            var sb = new StringBuilder();
            foreach (Machine m in list) sb.Append(m.Slot).Append('\t').Append(m.Name).Append('\t').Append(m.Iso).Append('\n');
            try { File.WriteAllText(MachinesCfgPath, sb.ToString()); } catch { }
        }

        // The chosen machine, or null when there is none at all. If the chosen one is gone, the first one takes its place.
        private static Machine ChosenMachine()
        {
            List<Machine> all = Machines();
            int s = VmSlot;
            Machine m = all.Find(x => x.Slot == s);
            if (m == null && all.Count > 0)
            {
                m = all[0];
                try { File.WriteAllText(SlotCfgPath, m.Slot.ToString()); } catch { }
            }
            return m;
        }

        // From the versions with VM1 to VM3 the settings were shared: a machine starts with those.
        private static void OwnSettings(int slot)
        {
            if (slot == 1 || File.Exists(OwnCfgOf("own.cfg", slot))) return;
            foreach (string f in OwnCfgs)
                try { if (File.Exists(Local(f)) && !File.Exists(OwnCfgOf(f, slot))) File.Copy(Local(f), OwnCfgOf(f, slot)); } catch { }
            try { File.WriteAllText(OwnCfgOf("own.cfg", slot), "1"); } catch { }
        }

        private void ChooseMachine(Machine m)
        {
            OwnSettings(m.Slot);
            try { File.WriteAllText(SlotCfgPath, m.Slot.ToString()); } catch { }
            RefreshStatus();
        }

        private static List<FileInfo> IsoFiles()
        {
            var list = new List<FileInfo>();
            try
            {
                list.AddRange(new DirectoryInfo(ApplicationData.Current.LocalFolder.Path).GetFiles("*.iso"));
                list.Sort((x, y) => y.LastWriteTimeUtc.CompareTo(x.LastWriteTimeUtc));
            }
            catch { }
            return list;
        }

        // The ISO file of the chosen machine if it is still there, or the newest one
        private static FileInfo ChosenIso(Machine m)
        {
            List<FileInfo> all = IsoFiles();
            FileInfo own = m == null || m.Iso.Length == 0 ? null : all.Find(f => string.Equals(f.Name, m.Iso, StringComparison.OrdinalIgnoreCase));
            return own ?? (all.Count > 0 ? all[0] : null);
        }

        private static string IsoText(FileInfo f) { return f.Name + "  (" + GbText(f.Length) + ")"; }

        // ---- names ----
        private static readonly string[] KnownNames = {
            "linuxmint", "Linux Mint", "lmde", "Linux Mint", "debian", "Debian", "xubuntu", "Xubuntu", "kubuntu", "Kubuntu", "lubuntu", "Lubuntu",
            "ubuntu", "Ubuntu", "fedora", "Fedora", "archlinux", "Arch Linux", "endeavour", "EndeavourOS", "manjaro", "Manjaro", "opensuse", "openSUSE",
            "minios", "MiniOS", "mx-", "MX Linux", "antix", "antiX", "zorin", "Zorin OS", "pop-os", "Pop!_OS", "kali", "Kali Linux", "alpine", "Alpine Linux",
            "puppy", "Puppy Linux", "fossapup", "Puppy Linux", "tinycore", "Tiny Core", "corelinux", "Tiny Core", "bodhi", "Bodhi Linux", "nixos", "NixOS",
            "void", "Void Linux", "slackware", "Slackware", "reactos", "ReactOS", "haiku", "Haiku", "freedos", "FreeDOS", "freebsd", "FreeBSD",
            "ghostbsd", "GhostBSD", "omarchy", "Omarchy", "cachyos", "CachyOS", "peppermint", "Peppermint", "q4os", "Q4OS", "devuan", "Devuan", "win", "Windows" };

        private static string NameFromIso(string iso)
        {
            string s = iso.ToLowerInvariant();
            for (int i = 0; i + 1 < KnownNames.Length; i += 2)
                if (s.Contains(KnownNames[i])) return KnownNames[i + 1];
            s = Path.GetFileNameWithoutExtension(iso);
            int cut = s.IndexOfAny(new char[] { '-', '_', ' ', '.' });
            return CleanName(cut > 2 ? s.Substring(0, cut) : s);
        }

        private static string CleanName(string s)
        {
            var sb = new StringBuilder();
            foreach (char c in s ?? "") if (c >= ' ' && sb.Length < 40) sb.Append(c);
            return sb.ToString().Trim();
        }

        // A name that no other machine has
        private static string FreeName(string name, List<Machine> all, int slot)
        {
            string s = name;
            for (int n = 2; all.Exists(x => x.Slot != slot && string.Equals(x.Title, s, StringComparison.OrdinalIgnoreCase)); n++) s = name + " " + n;
            return s;
        }

        private bool _naming;

        // Machines from before the list have no name. Linux itself has it on the disk, in the file /etc/os-release:
        // PRETTY_NAME="Debian GNU/Linux 13 (trixie)". The disk is read until that is found, beside everything else.
        private async void NameOldMachines()
        {
            if (_naming) return;
            _naming = true;
            try
            {
                foreach (Machine m in Machines())
                {
                    if (m.Name.Length > 0) continue;
                    string path = DiskPathOf(m.Slot);
                    string found = await Task.Run(() => NameFromDisk(path));
                    if (found == null) break;               // Linux was started in the meantime: next time
                    List<Machine> all = Machines();
                    Machine now = all.Find(x => x.Slot == m.Slot);
                    if (now == null || now.Name.Length > 0) continue;
                    now.Name = FreeName(found.Length > 0 ? found : "VM" + m.Slot, all, m.Slot);
                    SaveMachines(all);
                    RefreshStatus();
                    if (MachinePart.Visibility == Visibility.Visible && MachineListPart.Visibility == Visibility.Visible) ShowMachineList(false);
                }
            }
            catch { }
            _naming = false;
        }

        // "": nothing found. null: stopped, because Linux was started.
        private string NameFromDisk(string path)
        {
            byte[] want = Encoding.ASCII.GetBytes("PRETTY_NAME=\""), mini = Encoding.ASCII.GetBytes("/minios/");
            bool isMini = false;
            try
            {
                var buf = new byte[4 * 1024 * 1024];
                Stopwatch sw = Stopwatch.StartNew();
                using (var fs = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete, 4096, FileOptions.SequentialScan))
                {
                    int keep = 0, got;
                    while ((got = fs.Read(buf, keep, buf.Length - keep)) > 0 && sw.Elapsed.TotalSeconds < 40)
                    {
                        if (_qemuUsed) return null;
                        int n = keep + got;
                        for (int i = 0; i < n - 160; i++)
                        {
                            byte b = buf[i];
                            if (b == 'P' && StartsAt(buf, i, want))
                            {
                                int e = i + want.Length, a = e;
                                while (e < a + 100 && buf[e] >= 32 && buf[e] < 127 && buf[e] != '"') e++;
                                if (buf[e] == '"' && e > a + 2) { string s = ShortName(Encoding.ASCII.GetString(buf, a, e - a)); if (s.Length > 1) return s; }
                            }
                            else if (b == '/' && !isMini && StartsAt(buf, i, mini)) isMini = true;
                        }
                        keep = Math.Min(n, 160);
                        Array.Copy(buf, n - keep, buf, 0, keep);
                    }
                }
            }
            catch { }
            return isMini ? "MiniOS" : "";
        }

        private static bool StartsAt(byte[] buf, int at, byte[] want)
        {
            for (int k = 0; k < want.Length; k++) if (buf[at + k] != want[k]) return false;
            return true;
        }

        // "Debian GNU/Linux 13 (trixie)" is Debian, "Linux Mint 27" is Linux Mint
        private static string ShortName(string s)
        {
            int cut = s.IndexOf(" GNU/Linux", StringComparison.Ordinal);
            if (cut < 0) for (cut = 1; cut < s.Length; cut++) if (s[cut - 1] == ' ' && (s[cut] >= '0' && s[cut] <= '9' || s[cut] == '(')) break;
            return CleanName(cut > 0 && cut < s.Length ? s.Substring(0, cut) : s);
        }

        // ---- the list ----
        private void MachineButton_Click(object sender, RoutedEventArgs e)
        {
            if (MachinePart.Visibility == Visibility.Visible && MachineListPart.Visibility == Visibility.Visible) { CloseMachines(); return; }
            MachineMsg.Text = "";
            ShowMachineList(true);
        }

        private void ShowMachineList(bool focus)
        {
            LogPart.Visibility = Visibility.Collapsed;
            MachinePart.Visibility = Visibility.Visible;
            NewMachinePart.Visibility = Visibility.Collapsed;
            MachineListPart.Visibility = Visibility.Visible;
            RenameButton.Visibility = DeleteMachineButton.Visibility = IsoBootButton.Visibility = Visibility.Visible;
            List<Machine> all = Machines();
            Machine chosen = ChosenMachine();
            MachineList.Children.Clear();
            Control first = null;
            foreach (Machine m in all)
            {
                bool on = chosen != null && m.Slot == chosen.Slot;
                Machine it = m;
                Button b = MachineCard(m.Title, SizeText(DiskPathOf(m.Slot)) + " disk", on ? "chosen" : StateSavedFor(m.Slot) ? "saved state" : "", on);
                b.Click += (s, a) =>
                {
                    ChooseMachine(it);
                    MachineMsg.Text = it.Title + " is chosen. Press \"Start " + it.Title + "\" on the left.";
                    ShowMachineList(true);
                };
                MachineList.Children.Add(b);
                if (on || first == null) first = b;
            }
            Button add = MachineCard("+ New machine", "Name, disk size and ISO file", "", false);
            add.Click += (s, a) => ShowNewMachine();
            MachineList.Children.Add(add);
            RenameButton.IsEnabled = IsoBootButton.IsEnabled = DeleteMachineButton.IsEnabled = chosen != null;
            if (first == null) first = add;
            if (focus) FocusSoon(first);
        }

        private void FocusSoon(Control c)
        {
            var _u = Dispatcher.RunAsync(CoreDispatcherPriority.Low, () => { try { c.Focus(FocusState.Keyboard); } catch { } });
        }

        private static bool StateSavedFor(int slot)
        {
            try { return File.Exists(Local(slot == 1 ? "vmstate.bin" : "vmstate-" + slot + ".bin")); } catch { return false; }
        }

        private Button MachineCard(string title, string sub, string right, bool on)
        {
            var g = new Grid();
            g.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
            g.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
            var sp = new StackPanel();
            sp.Children.Add(new TextBlock { Text = title, FontSize = 17, FontWeight = FontWeights.SemiBold, Foreground = new SolidColorBrush(Colors.White), TextTrimming = TextTrimming.CharacterEllipsis });
            sp.Children.Add(new TextBlock { Text = sub, FontSize = 13, Foreground = new SolidColorBrush(Color.FromArgb(255, 208, 208, 208)), TextTrimming = TextTrimming.CharacterEllipsis });
            g.Children.Add(sp);
            if (right.Length > 0)
            {
                var r = new TextBlock { Text = right, FontSize = 14, Foreground = new SolidColorBrush(Color.FromArgb(255, 191, 232, 213)), VerticalAlignment = VerticalAlignment.Center, Margin = new Thickness(12, 0, 0, 0) };
                Grid.SetColumn(r, 1);
                g.Children.Add(r);
            }
            var b = new Button
            {
                Content = g,
                Style = (Style)Resources["MenuButton"],
                HorizontalContentAlignment = HorizontalAlignment.Stretch,
                Padding = new Thickness(14, 4, 14, 5),
                Margin = new Thickness(0, 0, 0, 5),
                BorderThickness = new Thickness(3),
                Background = new SolidColorBrush(on ? Color.FromArgb(255, 47, 74, 62) : Color.FromArgb(255, 61, 59, 58)),
                BorderBrush = new SolidColorBrush(on ? Color.FromArgb(255, 82, 179, 138) : Color.FromArgb(255, 61, 59, 58))
            };
            Windows.UI.Xaml.Automation.AutomationProperties.SetName(b, title + ", " + sub + (right.Length > 0 ? ", " + right : ""));
            return b;
        }

        private void CloseMachines()
        {
            ShowLog();
            RefreshStatus();
            ScrollLogToEnd();
        }

        // Back: from the form to the list, from the list to the messages
        private void MachineBackButton_Click(object sender, RoutedEventArgs e)
        {
            if (NewMachinePart.Visibility == Visibility.Visible) { MachineMsg.Text = ""; ShowMachineList(true); return; }
            CloseMachines();
            FocusSoon(BootDiskButton.IsEnabled ? BootDiskButton : MachineButton);
        }

        private void MachinePart_KeyDown(object sender, Windows.UI.Xaml.Input.KeyRoutedEventArgs e)
        {
            if (e.Key != Windows.System.VirtualKey.Escape && e.Key != Windows.System.VirtualKey.GamepadB) return;
            e.Handled = true;
            MachineBackButton_Click(sender, e);
        }

        private async void RenameButton_Click(object sender, RoutedEventArgs e)
        {
            Machine m = ChosenMachine();
            if (m == null) return;
            var box = new TextBox { Text = m.Title, MaxLength = 40 };
            box.SelectAll();
            var dlg = new ContentDialog { Title = "Name for " + m.Title, Content = box, PrimaryButtonText = "Save", CloseButtonText = "Cancel", DefaultButton = ContentDialogButton.Primary };
            ContentDialogResult r = ContentDialogResult.None;
            try { r = await dlg.ShowAsync(); } catch { return; }
            string name = CleanName(box.Text);
            if (r != ContentDialogResult.Primary || name.Length == 0) return;
            List<Machine> all = Machines();
            Machine now = all.Find(x => x.Slot == m.Slot);
            if (now == null) return;
            now.Name = FreeName(name, all, m.Slot);
            SaveMachines(all);
            RefreshStatus();
            MachineMsg.Text = "";
            ShowMachineList(true);
        }

        private async void DeleteMachineButton_Click(object sender, RoutedEventArgs e)
        {
            Machine m = ChosenMachine();
            if (m == null) return;
            if (_qemuUsed) { MachineMsg.Text = "Linux has run since the app opened. Close the app and open it again, then delete the machine."; return; }
            string path = DiskPathOf(m.Slot);
            var dlg = new ContentDialog
            {
                Title = "Delete " + m.Title + "?",
                Content = new TextBlock { Text = "Everything installed on " + m.Title + " (" + SizeText(path) + ") is deleted for good. The other machines and the ISO files are not touched.", TextWrapping = TextWrapping.Wrap },
                PrimaryButtonText = "Delete " + m.Title,
                CloseButtonText = "Cancel",
                DefaultButton = ContentDialogButton.Close
            };
            ContentDialogResult r = ContentDialogResult.None;
            try { r = await dlg.ShowAsync(); } catch { return; }
            if (r != ContentDialogResult.Primary) return;
            try
            {
                DeleteState();      // the chosen machine is this one
                File.Delete(path);
                string media = Local(m.Slot == 1 ? "media.img" : "media-" + m.Slot + ".img");
                if (File.Exists(media)) File.Delete(media);
                if (m.Slot != 1) { foreach (string f in OwnCfgs) File.Delete(OwnCfgOf(f, m.Slot)); File.Delete(OwnCfgOf("own.cfg", m.Slot)); }
                MachineMsg.Text = m.Title + " is deleted. Free space for the app: " + FreeText() + ".";
            }
            catch (Exception ex) { MachineMsg.Text = "Could not delete " + m.Title + ": " + ex.Message; }
            SaveMachines(Machines());
            ChosenMachine();
            RefreshStatus();
            ShowMachineList(true);
        }

        // Start the chosen machine from an ISO file: to install again, to repair it, or only to try a system
        private async void IsoBootButton_Click(object sender, RoutedEventArgs e)
        {
            Machine m = ChosenMachine();
            if (m == null) return;
            if (_qemuUsed) { MachineMsg.Text = "Linux has run since the app opened. Close the app and open it again first."; return; }
            List<FileInfo> isos = IsoFiles();
            if (isos.Count == 0) { MachineMsg.Text = "There is no ISO file. Put one into the folder LocalState with the Device Portal, or press + New machine and then \"Copy an ISO from a USB drive\"."; return; }
            FileInfo own = ChosenIso(m);
            var list = new ListView { SelectionMode = ListViewSelectionMode.Single, MaxHeight = 260 };
            foreach (FileInfo f in isos) list.Items.Add(IsoText(f));
            list.SelectedIndex = Math.Max(0, isos.FindIndex(f => own != null && f.Name == own.Name));
            var dlg = new ContentDialog
            {
                Title = "Boot " + m.Title + " from which ISO?",
                Content = list,
                PrimaryButtonText = "Boot",
                SecondaryButtonText = "Delete this ISO",
                CloseButtonText = "Cancel",
                DefaultButton = ContentDialogButton.Primary
            };
            ContentDialogResult r = ContentDialogResult.None;
            try { r = await dlg.ShowAsync(); } catch { return; }
            if (r == ContentDialogResult.None || list.SelectedIndex < 0) return;
            FileInfo iso = isos[list.SelectedIndex];
            if (r == ContentDialogResult.Primary) { BootIso(m, iso); return; }
            var ask = new ContentDialog { Title = "Delete " + iso.Name + "?", Content = new TextBlock { Text = "It takes " + GbText(iso.Length) + ". The machines are not touched.", TextWrapping = TextWrapping.Wrap }, PrimaryButtonText = "Delete", CloseButtonText = "Cancel", DefaultButton = ContentDialogButton.Close };
            try { r = await ask.ShowAsync(); } catch { return; }
            if (r != ContentDialogResult.Primary) return;
            try { iso.Delete(); MachineMsg.Text = iso.Name + " is deleted. Free space for the app: " + FreeText() + "."; }
            catch (Exception ex) { MachineMsg.Text = "Could not delete " + iso.Name + ": " + ex.Message; }
            RefreshStatus();
            ShowMachineList(true);
        }

        // ---- a new machine ----
        private static readonly int[] NewSizes = { 10, 15, 20, 25, 30, 35, 40, 50, 60, 80, 100, 120, 160, 200 };
        private int _newSize = 25;
        private string _newIso = "";        // "": none
        private bool _nameTyped;
        private string _nameSet = "";

        private void ShowNewMachine()
        {
            List<FileInfo> isos = IsoFiles();
            _newIso = isos.Count > 0 ? isos[0].Name : "";
            _nameTyped = false;
            MachineMsg.Text = "";
            MachineListPart.Visibility = Visibility.Collapsed;
            NewMachinePart.Visibility = Visibility.Visible;
            RenameButton.Visibility = DeleteMachineButton.Visibility = IsoBootButton.Visibility = Visibility.Collapsed;
            ShowNewValues();
            FocusSoon(NewSizeButton);
        }

        private void ShowNewValues()
        {
            if (!_nameTyped)
            {
                _nameSet = FreeName(_newIso.Length > 0 ? NameFromIso(_newIso) : "Linux", Machines(), 0);
                NewNameBox.Text = _nameSet;
            }
            NewSizeButton.Content = _newSize + " GB  (press to change)";
            NewIsoButton.Content = _newIso.Length > 0 ? _newIso + "  (press to change)" : IsoFiles().Count > 0 ? "none  (press to change)" : "none yet";
            NewSpaceText.Text = "Free space for the app: " + FreeText();
        }

        private void NewNameBox_TextChanged(object sender, TextChangedEventArgs e)
        {
            if (NewNameBox.Text != _nameSet) _nameTyped = true;
        }

        private void NewSizeButton_Click(object sender, RoutedEventArgs e)
        {
            _newSize = NewSizes[(Array.IndexOf(NewSizes, _newSize) + 1) % NewSizes.Length];
            ShowNewValues();
        }

        private void NewIsoButton_Click(object sender, RoutedEventArgs e)
        {
            List<FileInfo> isos = IsoFiles();
            if (isos.Count == 0) { MachineMsg.Text = "Put an .iso file into the folder LocalState with the Device Portal, or copy one from a USB drive."; return; }
            int i = isos.FindIndex(f => f.Name == _newIso) + 1;
            _newIso = i < isos.Count ? isos[i].Name : "";
            ShowNewValues();
        }

        private async void CopyIsoButton_Click(object sender, RoutedEventArgs e)
        {
            CopyIsoButton.IsEnabled = false;
            string name = await PickIso();
            CopyIsoButton.IsEnabled = true;
            if (name != null) _newIso = name;
            if (NewMachinePart.Visibility == Visibility.Visible) ShowNewValues();
        }

        private async void CreateMachineButton_Click(object sender, RoutedEventArgs e)
        {
            if (_qemuUsed) { MachineMsg.Text = "Linux has run since the app opened. Close the app and open it again first."; return; }
            List<Machine> all = Machines();
            int slot = 1;
            while (slot <= MachinesMax && all.Exists(x => x.Slot == slot)) slot++;
            if (slot > MachinesMax) { MachineMsg.Text = "There are too many machines."; return; }
            string name = CleanName(NewNameBox.Text);
            if (name.Length == 0) name = _newIso.Length > 0 ? NameFromIso(_newIso) : "Linux";
            name = FreeName(name, all, slot);
            long size = _newSize * 1024L * 1024L * 1024L, free = FreeBytes();
            FileInfo iso = _newIso.Length == 0 ? null : IsoFiles().Find(f => f.Name == _newIso);
            if (free >= 0 && free < Math.Min(size, 14L * 1024 * 1024 * 1024))
            {
                var dlg = new ContentDialog
                {
                    Title = "Only " + GbText(free) + " is free",
                    Content = new TextBlock { Text = "The disk only takes the space that is really used, but a Linux with a desktop needs about 8 to 14 GB. When the storage is full, the machine stops. Delete a machine or an ISO file that you do not need first.", TextWrapping = TextWrapping.Wrap },
                    PrimaryButtonText = "Create it anyway",
                    CloseButtonText = "Cancel",
                    DefaultButton = ContentDialogButton.Close
                };
                ContentDialogResult r = ContentDialogResult.None;
                try { r = await dlg.ShowAsync(); } catch { return; }
                if (r != ContentDialogResult.Primary) return;
            }
            string path = DiskPathOf(slot);
            ResetLog();
            Log("=== NEW MACHINE " + name + " (disk of " + _newSize + " GB, file " + Path.GetFileName(path) + ") ===");
            Log("Free space for the app: " + FreeText());
            try
            {
                if (File.Exists(path)) File.Delete(path);       // an empty file left over from a failed try
                bool sparse = CreateRawDisk(path, size);
                Log("The disk is made" + (sparse ? " and only takes the space that Linux uses." : ", in its full size (this storage does not allow files that grow)."));
            }
            catch (Exception ex)
            {
                Log("Could not create the disk: " + ex.GetType().Name + ": " + ex.Message);
                MachineMsg.Text = "Could not create the disk: " + ex.Message + " Free space for the app: " + FreeText() + ".";
                try { if (File.Exists(path) && !DiskExists(path)) File.Delete(path); } catch { }
                return;
            }
            all = Machines();
            Machine m = all.Find(x => x.Slot == slot);
            if (m == null) { MachineMsg.Text = "Could not create the disk. Free space for the app: " + FreeText() + "."; return; }
            m.Name = name;
            m.Iso = iso == null ? "" : iso.Name;
            SaveMachines(all);
            foreach (string f in OwnCfgs) try { if (slot != 1) File.Delete(OwnCfgOf(f, slot)); } catch { }
            try { if (slot != 1) File.WriteAllText(OwnCfgOf("own.cfg", slot), "1"); } catch { }      // the recommended settings
            ChooseMachine(m);
            DeleteState();
            if (iso != null) { BootIso(m, iso); return; }
            MachineMsg.Text = name + " is ready. It has no ISO file, so there is nothing to start yet.";
            ShowMachineList(true);
        }

        // ---- the storage of the app is nearly full ----
        private const string FullText = "Linux is paused: the storage of the app is full.\nDelete a file in the folder LocalState with the Device Portal, then Linux goes on by itself.";
        private DateTime _spaceLooked;
        private int _spaceSaid;
        private bool _spacePaused, _spaceBusy;
        private async void WatchSpace()
        {
            if (_spaceBusy || (DateTime.UtcNow - _spaceLooked).TotalSeconds < 5) return;
            _spaceLooked = DateTime.UtcNow;
            long free = FreeBytes();
            if (free < 0) return;
            _spaceBusy = true;
            try
            {
                // The engine pauses Linux when it cannot write to the disk any more.
                if (!_spacePaused && free < 100L * 1024 * 1024)
                {
                    string st = await Task.Run(() => { try { return Hmp("info status", 2000); } catch { return null; } });
                    if (st != null && st.Contains("io-error")) { _spacePaused = true; VmStatus.Text = FullText; }
                }
                else if (_spacePaused && free > 250L * 1024 * 1024)
                {
                    await Task.Run(() => { try { Hmp("cont", 2000); } catch { } });
                    _spacePaused = false;
                    if (VmStatus.Text == FullText) VmStatus.Text = "";
                }
                int level = free < 400L * 1024 * 1024 ? 2 : free < 1200L * 1024 * 1024 ? 1 : 0;
                if (level > _spaceSaid && !_spacePaused) ShowVmNote("The storage of the app is nearly full: " + (free / (1024 * 1024)) + " MB left.\nLinux stops when it is full, so delete an ISO file or a machine soon.");
                _spaceSaid = level;
            }
            catch { }
            _spaceBusy = false;
        }
    }
}
