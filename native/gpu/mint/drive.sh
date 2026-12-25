wget -q -O /tmp/drive.py http://10.0.2.2:8000/drive.py
sudo LC_CTYPE=en_US.UTF-8 python3 -u -OO /tmp/drive.py 2>&1 | sudo tee -a /var/log/live-installer.log | tail -c 3000 > /tmp/d.txt; wget -qO- --post-file=/tmp/d.txt http://10.0.2.2:8000/driver
