#requires -version 5.1
# CyberAquarium firmware flasher GUI (Windows PowerShell 5.1 + WinForms)
# Template: __FW_VERSION__ is replaced by tools/make_flasher.py, which also
# re-saves this file as UTF-8 with BOM so Windows PowerShell reads Chinese text.

Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
Add-Type -Namespace Native -Name Dpi -MemberDefinition '[DllImport("user32.dll")] public static extern bool SetProcessDPIAware();'
[void][Native.Dpi]::SetProcessDPIAware()
[System.Windows.Forms.Application]::EnableVisualStyles()

$script:AppTitle  = '赛博鱼缸 CyberAquarium 烧录工具 v__FW_VERSION__'
$script:ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$script:Esptool   = Join-Path $script:ScriptDir 'esptool.exe'
$script:Baud      = '921600'
$script:Parts     = @(
    [pscustomobject]@{ Offset = '0x0';     File = 'bootloader.bin' },
    [pscustomobject]@{ Offset = '0x8000';  File = 'partitions.bin' },
    [pscustomobject]@{ Offset = '0x20000'; File = 'firmware.bin' }
)
$script:Ports      = @()
$script:Proc       = $null
$script:LogOut     = $null
$script:LogErr     = $null
$script:Flashing   = $false
$script:Timer      = $null
$script:UiFont     = New-Object System.Drawing.Font('Microsoft YaHei UI', 9)

function Get-PortList {
    $result = New-Object System.Collections.ArrayList
    $seen = @{}
    try {
        $devs = Get-CimInstance -ClassName Win32_PnPEntity -ErrorAction Stop | Where-Object { $_.Name -and ($_.Name -match '\(COM\d+\)') }
        foreach ($d in $devs) {
            if ($d.Name -match '\((COM\d+)\)') {
                $com = $Matches[1]
                if (-not $seen.ContainsKey($com)) {
                    $seen[$com] = $true
                    [void]$result.Add([pscustomobject]@{ Port = $com; Name = $d.Name })
                }
            }
        }
    } catch { }
    foreach ($p in [System.IO.Ports.SerialPort]::GetPortNames()) {
        if (-not $seen.ContainsKey($p)) {
            $seen[$p] = $true
            [void]$result.Add([pscustomobject]@{ Port = $p; Name = $p })
        }
    }
    $sorted = @($result | Sort-Object { try { [int]($_.Port -replace '[^0-9]', '') } catch { 9999 } })
    return $sorted
}

function Read-SharedText([string]$path) {
    if (-not $path -or -not (Test-Path -LiteralPath $path)) { return '' }
    try {
        $fs = New-Object System.IO.FileStream($path, [System.IO.FileMode]::Open, [System.IO.FileAccess]::Read, ([System.IO.FileShare]::ReadWrite -bor [System.IO.FileShare]::Delete))
        $sr = New-Object System.IO.StreamReader($fs, [System.Text.Encoding]::UTF8)
        $t = $sr.ReadToEnd()
        $sr.Close()
        $fs.Close()
        return $t
    } catch { return '' }
}

function Set-Status([string]$text, [System.Drawing.Color]$color) {
    $lblStatus.Text = $text
    $lblStatus.ForeColor = $color
}

function Update-Ports {
    $script:Ports = @(Get-PortList)
    $combo.Items.Clear()
    foreach ($p in $script:Ports) {
        if ($p.Name -eq $p.Port) {
            [void]$combo.Items.Add($p.Port)
        } else {
            [void]$combo.Items.Add("$($p.Port)  —  $($p.Name)")
        }
    }
    if ($script:Ports.Count -gt 0) {
        $idx = 0
        for ($i = 0; $i -lt $script:Ports.Count; $i++) {
            if ($script:Ports[$i].Name -match 'JTAG|USB|CP210|CH34|CH910|Silicon|WCH|ESP') { $idx = $i; break }
        }
        $combo.SelectedIndex = $idx
        Set-Status "检测到 $($script:Ports.Count) 个串口，选中 $($script:Ports[$idx].Port)" ([System.Drawing.Color]::FromArgb(40, 40, 40))
    } else {
        Set-Status '未检测到串口：请连接板子（必要时按住 BOOT 再插线），然后点「刷新」' ([System.Drawing.Color]::FromArgb(192, 0, 0))
    }
}

function Finish-Flash([bool]$ok, [string]$msg) {
    $script:Timer.Stop()
    $script:Flashing = $false
    $btnFlash.Enabled = $true
    $btnRefresh.Enabled = $true
    $combo.Enabled = $true
    $bar.Visible = $false
    if ($ok) {
        Set-Status $msg ([System.Drawing.Color]::FromArgb(0, 128, 0))
    } else {
        Set-Status $msg ([System.Drawing.Color]::FromArgb(192, 0, 0))
        $hint = "烧录未成功。`r`n`r`n常见原因与处理：`r`n1. 板子没有进入下载模式：按住 BOOT 键再插 USB 线（或按住 BOOT 点一下 RESET），然后点「刷新」重试。`r`n2. 串口被占用：关闭串口监视器 / PlatformIO monitor / 浏览器里的鱼缸控制台页面。`r`n3. 选错 COM 口，或 USB 线只能充电不能传数据。`r`n`r`n详细日志见窗口下方。"
        [void][System.Windows.Forms.MessageBox]::Show($form, $hint, $script:AppTitle, [System.Windows.Forms.MessageBoxButtons]::OK, [System.Windows.Forms.MessageBoxIcon]::Warning)
    }
    foreach ($f in @($script:LogOut, $script:LogErr)) {
        if ($f -and (Test-Path -LiteralPath $f)) { try { Remove-Item -LiteralPath $f -Force -ErrorAction SilentlyContinue } catch { } }
    }
    $script:LogOut = $null
    $script:LogErr = $null
    $script:Proc = $null
}

function Start-Flash {
    if ($script:Flashing) { return }
    if ($script:Ports.Count -eq 0) {
        [void][System.Windows.Forms.MessageBox]::Show($form, '未检测到串口。请先连接板子（必要时按住 BOOT 再插线），然后点「刷新」。', $script:AppTitle, [System.Windows.Forms.MessageBoxButtons]::OK, [System.Windows.Forms.MessageBoxIcon]::Warning)
        return
    }
    $idx = $combo.SelectedIndex
    if ($idx -lt 0 -or $idx -ge $script:Ports.Count) {
        [void][System.Windows.Forms.MessageBox]::Show($form, '请先在下拉框中选择串口。', $script:AppTitle, [System.Windows.Forms.MessageBoxButtons]::OK, [System.Windows.Forms.MessageBoxIcon]::Warning)
        return
    }
    $port = $script:Ports[$idx].Port
    foreach ($p in $script:Parts) {
        if (-not (Test-Path -LiteralPath (Join-Path $script:ScriptDir $p.File))) {
            [void][System.Windows.Forms.MessageBox]::Show($form, "缺少固件文件：$($p.File)。请重新解压完整的烧录工具文件夹。", $script:AppTitle, [System.Windows.Forms.MessageBoxButtons]::OK, [System.Windows.Forms.MessageBoxIcon]::Error)
            return
        }
    }
    if (-not (Test-Path -LiteralPath $script:Esptool)) {
        [void][System.Windows.Forms.MessageBox]::Show($form, '缺少 esptool.exe。请重新解压完整的烧录工具文件夹。', $script:AppTitle, [System.Windows.Forms.MessageBoxButtons]::OK, [System.Windows.Forms.MessageBoxIcon]::Error)
        return
    }

    $script:Flashing = $true
    $btnFlash.Enabled = $false
    $btnRefresh.Enabled = $false
    $combo.Enabled = $false
    $bar.Visible = $true
    $txtLog.Text = ''
    Set-Status "正在通过 $port 连接并烧录，请勿拔线（约 15~30 秒）..." ([System.Drawing.Color]::FromArgb(0, 90, 180))

    $script:LogOut = [System.IO.Path]::GetTempFileName()
    $script:LogErr = [System.IO.Path]::GetTempFileName()
    $argList = @('--chip', 'esp32s3', '--port', $port, '--baud', $script:Baud, '--before', 'default-reset', '--after', 'hard-reset', 'write-flash')
    foreach ($p in $script:Parts) {
        $argList += $p.Offset
        $argList += $p.File
    }
    try {
        $script:Proc = Start-Process -FilePath $script:Esptool -ArgumentList $argList -WorkingDirectory $script:ScriptDir -RedirectStandardOutput $script:LogOut -RedirectStandardError $script:LogErr -WindowStyle Hidden -PassThru
    } catch {
        Finish-Flash $false "无法启动 esptool：$($_.Exception.Message)"
        return
    }
    $script:Timer.Start()
}

try {
    $form = New-Object System.Windows.Forms.Form
    $form.Text = $script:AppTitle
    $form.ClientSize = New-Object System.Drawing.Size(640, 524)
    $form.StartPosition = 'CenterScreen'
    $form.FormBorderStyle = 'FixedSingle'
    $form.MaximizeBox = $false
    $form.Font = $script:UiFont

    $lblInfo = New-Object System.Windows.Forms.Label
    $lblInfo.Location = New-Object System.Drawing.Point(16, 12)
    $lblInfo.Size = New-Object System.Drawing.Size(608, 72)
    $lblInfo.Text = "适用硬件：微雪 ESP32-S3-Touch-LCD-1.54（16MB Flash + 8MB PSRAM）`r`n1. 用 USB-C 数据线连接板子；若板子已开机无法连接，先按住 BOOT 键再插线。`r`n2. 选择串口后点击「开始烧录」，完成后板子会自动重启进入鱼缸。`r`n3. 只更新程序与分区，不清除已保存的 Wi-Fi 和设置。"
    $form.Controls.Add($lblInfo)

    $lblPort = New-Object System.Windows.Forms.Label
    $lblPort.Location = New-Object System.Drawing.Point(16, 100)
    $lblPort.Size = New-Object System.Drawing.Size(44, 22)
    $lblPort.TextAlign = 'MiddleLeft'
    $lblPort.Text = '串口：'
    $form.Controls.Add($lblPort)

    $combo = New-Object System.Windows.Forms.ComboBox
    $combo.Location = New-Object System.Drawing.Point(62, 97)
    $combo.Size = New-Object System.Drawing.Size(482, 26)
    $combo.DropDownStyle = 'DropDownList'
    $form.Controls.Add($combo)

    $btnRefresh = New-Object System.Windows.Forms.Button
    $btnRefresh.Location = New-Object System.Drawing.Point(552, 96)
    $btnRefresh.Size = New-Object System.Drawing.Size(72, 28)
    $btnRefresh.Text = '刷新'
    $form.Controls.Add($btnRefresh)

    $btnFlash = New-Object System.Windows.Forms.Button
    $btnFlash.Location = New-Object System.Drawing.Point(16, 138)
    $btnFlash.Size = New-Object System.Drawing.Size(608, 42)
    $btnFlash.Text = '开始烧录'
    $btnFlash.Font = New-Object System.Drawing.Font('Microsoft YaHei UI', 12, [System.Drawing.FontStyle]::Bold)
    $form.Controls.Add($btnFlash)

    $lblStatus = New-Object System.Windows.Forms.Label
    $lblStatus.Location = New-Object System.Drawing.Point(16, 188)
    $lblStatus.Size = New-Object System.Drawing.Size(608, 22)
    $lblStatus.Font = New-Object System.Drawing.Font('Microsoft YaHei UI', 9, [System.Drawing.FontStyle]::Bold)
    $lblStatus.Text = '就绪'
    $form.Controls.Add($lblStatus)

    $txtLog = New-Object System.Windows.Forms.TextBox
    $txtLog.Location = New-Object System.Drawing.Point(16, 216)
    $txtLog.Size = New-Object System.Drawing.Size(608, 272)
    $txtLog.Multiline = $true
    $txtLog.ReadOnly = $true
    $txtLog.ScrollBars = 'Vertical'
    $txtLog.BackColor = [System.Drawing.Color]::White
    $txtLog.Font = New-Object System.Drawing.Font('Consolas', 9)
    $form.Controls.Add($txtLog)

    $bar = New-Object System.Windows.Forms.ProgressBar
    $bar.Location = New-Object System.Drawing.Point(16, 496)
    $bar.Size = New-Object System.Drawing.Size(608, 16)
    $bar.Style = 'Marquee'
    $bar.Visible = $false
    $form.Controls.Add($bar)

    $script:Timer = New-Object System.Windows.Forms.Timer
    $script:Timer.Interval = 250
    $script:Timer.Add_Tick({
        $text = (Read-SharedText $script:LogOut) + (Read-SharedText $script:LogErr)
        if ($text -ne $txtLog.Text) {
            $txtLog.Text = $text
            $txtLog.SelectionStart = $txtLog.Text.Length
            $txtLog.ScrollToCaret()
        }
        if ($script:Proc -and $script:Proc.HasExited) {
            $text = (Read-SharedText $script:LogOut) + (Read-SharedText $script:LogErr)
            if ($text -ne $txtLog.Text) {
                $txtLog.Text = $text
                $txtLog.SelectionStart = $txtLog.Text.Length
                $txtLog.ScrollToCaret()
            }
            $code = $script:Proc.ExitCode
            if ($code -eq 0) {
                Finish-Flash $true '烧录成功！板子会自动重启并进入鱼缸。'
            } else {
                Finish-Flash $false "烧录失败（esptool 退出码 $code），请看弹窗提示和下方日志。"
            }
        }
    })

    $btnRefresh.Add_Click({ if (-not $script:Flashing) { Update-Ports } })
    $btnFlash.Add_Click({ Start-Flash })
    $form.Add_Shown({ Update-Ports })
    $form.Add_FormClosing({
        if ($script:Flashing) {
            $_.Cancel = $true
            [void][System.Windows.Forms.MessageBox]::Show($form, '正在烧录中，请等待完成后再关闭窗口。', $script:AppTitle, [System.Windows.Forms.MessageBoxButtons]::OK, [System.Windows.Forms.MessageBoxIcon]::Information)
        }
    })

    [void]$form.ShowDialog()
} catch {
    [void][System.Windows.Forms.MessageBox]::Show("启动烧录工具失败：`r`n$($_.Exception.Message)", '赛博鱼缸烧录工具', [System.Windows.Forms.MessageBoxButtons]::OK, [System.Windows.Forms.MessageBoxIcon]::Error)
}
