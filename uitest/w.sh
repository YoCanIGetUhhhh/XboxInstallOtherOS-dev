cd /tmp; U=http://10.0.2.2:8000
wget -qO- "$U/swap_$(swapon --show=NAME,SIZE,USED,PRIO --noheadings | tr -s ' \n' '__')_ahead_$(cat /sys/block/vda/queue/read_ahead_kb)_$(cat /sys/block/vdb/queue/read_ahead_kb)" > /dev/null 2>&1
wget -qO- "$U/groups_$(cat /proc/sys/kernel/sched_autogroup_enabled)$(cut -d: -f3 /proc/self/cgroup | tr / _)__$(cat /sys/fs/cgroup/cgroup.subtree_control | tr " " _)__failed_$(systemctl --failed --no-legend | wc -l)" > /dev/null 2>&1
for p in full932 d3d9test32 scene932; do wget -q $U/$p.exe; done; ls -l /dev/shm; wine --version
export WINEDEBUG=-all WINEDLLOVERRIDES='mscoree,mshtml='
wineboot > /dev/null 2>&1; echo "1 plain Wine"; wine full932.exe 640 480 8 w | grep "card\|present"
echo "2 our library in the folder of the program"; mkdir -p own; cp full932.exe d3d9test32.exe own/; cp /dev/shm/xbox-vm-d3d32.dll own/d3d9.dll
(cd own; export WINEDLLOVERRIDES='mscoree,mshtml=;d3d9=n'; wine full932.exe 640 480 8 w | grep "card\|present"; wine full932.exe 800 600 10 | grep "card\|present"; wine d3d9test32.exe | grep "card\|TEST\|speed\|wrong")
echo "3 Proton"; v=GE-Proton10-34; mkdir -p ~/ge ~/pfx-a; wget -qO ~/p.tar.gz "https://github.com/GloriousEggroll/proton-ge-custom/releases/download/$v/$v.tar.gz"; tar xf ~/p.tar.gz -C ~/ge; rm -f ~/p.tar.gz
unset WINEDLLOVERRIDES; export STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0 PROTONFIXES_DISABLE=1 STEAM_COMPAT_DATA_PATH=$HOME/pfx-a; P="$HOME/ge/$v/proton run"
$P cmd /c 'Z:\tmp\full932.exe 640 480 12 w > Z:\tmp\a.txt' > /dev/null 2>&1; grep "card\|present" a.txt
$P cmd /c 'Z:\tmp\full932.exe 800 600 12 > Z:\tmp\a.txt' > /dev/null 2>&1; grep "card\|present" a.txt
$P cmd /c 'Z:\tmp\d3d9test32.exe > Z:\tmp\a.txt' > /dev/null 2>&1; grep "card\|TEST\|speed\|wrong" a.txt
echo done; sleep 12; wget -qO- $U/end; sleep 200
