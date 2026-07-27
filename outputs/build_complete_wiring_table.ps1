$ErrorActionPreference = "Stop"

$outDir = "D:\balance_bike\remote_control\outputs"
$file = Join-Path $outDir "complete_wiring_table.xlsx"
$jsonPath = Join-Path $outDir "complete_wiring_table.batch.json"
$utf8 = New-Object System.Text.UTF8Encoding($false)

function Write-Utf8File([string]$Path, [string]$Content) {
    [System.IO.File]::WriteAllText($Path, $Content, $utf8)
}

function New-MinimalXlsx([string]$XlsxPath) {
    $root = Join-Path $env:TEMP ("xlsx_pkg_" + [guid]::NewGuid().ToString())
    New-Item -ItemType Directory -Force $root | Out-Null
    New-Item -ItemType Directory -Force (Join-Path $root "_rels") | Out-Null
    New-Item -ItemType Directory -Force (Join-Path $root "docProps") | Out-Null
    New-Item -ItemType Directory -Force (Join-Path $root "xl") | Out-Null
    New-Item -ItemType Directory -Force (Join-Path $root "xl\_rels") | Out-Null
    New-Item -ItemType Directory -Force (Join-Path $root "xl\worksheets") | Out-Null

    Write-Utf8File (Join-Path $root "[Content_Types].xml") @'
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
  <Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>
  <Default Extension="xml" ContentType="application/xml"/>
  <Override PartName="/xl/workbook.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml"/>
  <Override PartName="/xl/worksheets/sheet1.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml"/>
  <Override PartName="/docProps/core.xml" ContentType="application/vnd.openxmlformats-package.core-properties+xml"/>
  <Override PartName="/docProps/app.xml" ContentType="application/vnd.openxmlformats-officedocument.extended-properties+xml"/>
</Types>
'@

    Write-Utf8File (Join-Path $root "_rels\.rels") @'
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
  <Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="xl/workbook.xml"/>
  <Relationship Id="rId2" Type="http://schemas.openxmlformats.org/package/2006/relationships/metadata/core-properties" Target="docProps/core.xml"/>
  <Relationship Id="rId3" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/extended-properties" Target="docProps/app.xml"/>
</Relationships>
'@

    Write-Utf8File (Join-Path $root "docProps\core.xml") @'
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<cp:coreProperties xmlns:cp="http://schemas.openxmlformats.org/package/2006/metadata/core-properties" xmlns:dc="http://purl.org/dc/elements/1.1/" xmlns:dcterms="http://purl.org/dc/terms/" xmlns:dcmitype="http://purl.org/dc/dcmitype/" xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance">
  <dc:title>complete wiring table</dc:title>
  <dc:creator>Codex</dc:creator>
  <cp:lastModifiedBy>Codex</cp:lastModifiedBy>
  <dcterms:created xsi:type="dcterms:W3CDTF">2026-07-03T00:00:00Z</dcterms:created>
  <dcterms:modified xsi:type="dcterms:W3CDTF">2026-07-03T00:00:00Z</dcterms:modified>
</cp:coreProperties>
'@

    Write-Utf8File (Join-Path $root "docProps\app.xml") @'
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Properties xmlns="http://schemas.openxmlformats.org/officeDocument/2006/extended-properties" xmlns:vt="http://schemas.openxmlformats.org/officeDocument/2006/docPropsVTypes">
  <Application>Microsoft Excel</Application>
</Properties>
'@

    Write-Utf8File (Join-Path $root "xl\workbook.xml") @'
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main" xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">
  <sheets>
    <sheet name="Sheet1" sheetId="1" r:id="rId1"/>
  </sheets>
</workbook>
'@

    Write-Utf8File (Join-Path $root "xl\_rels\workbook.xml.rels") @'
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
  <Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" Target="worksheets/sheet1.xml"/>
</Relationships>
'@

    Write-Utf8File (Join-Path $root "xl\worksheets\sheet1.xml") @'
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">
  <sheetData/>
</worksheet>
'@

    if (Test-Path $XlsxPath) { Remove-Item $XlsxPath -Force }
    Add-Type -AssemblyName System.IO.Compression
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $zipPath = $XlsxPath + ".zip"
    if (Test-Path $zipPath) { Remove-Item $zipPath -Force }
    $zip = [System.IO.Compression.ZipFile]::Open($zipPath, [System.IO.Compression.ZipArchiveMode]::Create)
    [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, (Join-Path $root "[Content_Types].xml"), "[Content_Types].xml") | Out-Null
    [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, (Join-Path $root "_rels\.rels"), "_rels/.rels") | Out-Null
    [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, (Join-Path $root "docProps\app.xml"), "docProps/app.xml") | Out-Null
    [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, (Join-Path $root "docProps\core.xml"), "docProps/core.xml") | Out-Null
    [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, (Join-Path $root "xl\workbook.xml"), "xl/workbook.xml") | Out-Null
    [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, (Join-Path $root "xl\_rels\workbook.xml.rels"), "xl/_rels/workbook.xml.rels") | Out-Null
    [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, (Join-Path $root "xl\worksheets\sheet1.xml"), "xl/worksheets/sheet1.xml") | Out-Null
    $zip.Dispose()
    Move-Item -Force $zipPath $XlsxPath
    Remove-Item -Recurse -Force $root
}

function Add-ValueOp([System.Collections.Generic.List[object]]$ops, [string]$cell, $value) {
    $ops.Add([ordered]@{
        command = "set"
        path = "/Sheet1/$cell"
        props = @{ value = $value }
    })
}

function Add-FormulaOp([System.Collections.Generic.List[object]]$ops, [string]$cell, [string]$formula) {
    $ops.Add([ordered]@{
        command = "set"
        path = "/Sheet1/$cell"
        props = @{ formula = $formula }
    })
}

function Add-StyleOp([System.Collections.Generic.List[object]]$ops, [string]$path, [hashtable]$props) {
    $ops.Add([ordered]@{
        command = "set"
        path = $path
        props = $props
    })
}

function Add-Section([System.Collections.Generic.List[object]]$ops, [int]$row, [string]$title) {
    Add-ValueOp $ops "A$row" $title
    Add-StyleOp $ops "/Sheet1/A$row" @{ bold = "true"; fill = "D9EAF7" }
}

function Add-Headers([System.Collections.Generic.List[object]]$ops, [int]$row) {
    $headers = @("模块", "模块端", "接到哪里", "备注")
    $cols = @("A", "B", "C", "D")
    for ($i = 0; $i -lt $headers.Count; $i++) {
        Add-ValueOp $ops ($cols[$i] + $row) $headers[$i]
        Add-StyleOp $ops "/Sheet1/$($cols[$i])$row" @{ bold = "true"; fill = "1F4E79"; "font.color" = "FFFFFF" }
    }
}

function Add-Row4([System.Collections.Generic.List[object]]$ops, [int]$row, [string[]]$data) {
    $cols = @("A", "B", "C", "D")
    for ($i = 0; $i -lt 4; $i++) {
        Add-ValueOp $ops ($cols[$i] + $row) $data[$i]
    }
}

New-Item -ItemType Directory -Force $outDir | Out-Null
New-MinimalXlsx $file

$ops = [System.Collections.Generic.List[object]]::new()

Add-ValueOp $ops "A1" "遥控器/游戏机完整版接线表"
Add-StyleOp $ops "/Sheet1/A1" @{ bold = "true"; "font.size" = 14 }

Add-Section $ops 3 "电源总表"
Add-Headers $ops 4

$powerRows = @(
    @("2000mAh锂电池", "BAT+", "升压/充电模块 B+", "电池正极"),
    @("2000mAh锂电池", "BAT-", "升压/充电模块 B-", "电池负极"),
    @("升压/充电模块", "OUT+ / 5V", "C8T6 最小系统板 5V/VIN", "整机主输入电源"),
    @("升压/充电模块", "OUT- / GND", "C8T6 最小系统板 GND", "电源地"),
    @("C8T6 最小系统板", "3V3", "所有 3.3V 外设 VCC", "默认外设供电母线"),
    @("C8T6 最小系统板", "GND", "所有外设 GND", "全系统共地")
)

$row = 5
foreach ($r in $powerRows) {
    Add-Row4 $ops $row $r
    $row++
}

Add-Section $ops 12 "信号连线表"
Add-Headers $ops 13

$signalRows = @(
    @("ST7789 屏幕", "VCC", "3V3", "建议 3.3V"),
    @("ST7789 屏幕", "GND", "GND", ""),
    @("ST7789 屏幕", "BL/LED", "PA1", "背光控制"),
    @("ST7789 屏幕", "RST", "PA2", "复位"),
    @("ST7789 屏幕", "DC", "PA3", "数据/命令"),
    @("ST7789 屏幕", "CS", "PA4", "片选"),
    @("ST7789 屏幕", "SCL/SCK", "PA5 (SPI1_SCK)", "SPI 时钟"),
    @("ST7789 屏幕", "SDA/MOSI", "PA7 (SPI1_MOSI)", "SPI 数据"),
    @("摇杆1", "VCC", "3V3", ""),
    @("摇杆1", "GND", "GND", ""),
    @("摇杆1", "VRx", "PB0 (ADC1_IN8)", "X 轴模拟量"),
    @("摇杆1", "VRy", "PB1 (ADC1_IN9)", "Y 轴模拟量"),
    @("摇杆1", "SW", "PA6", "按键输入"),
    @("摇杆2", "VCC", "3V3", ""),
    @("摇杆2", "GND", "GND", ""),
    @("摇杆2", "VRx", "ADS1115 AIN0", "外扩 ADC"),
    @("摇杆2", "VRy", "ADS1115 AIN1", "外扩 ADC"),
    @("摇杆2", "SW", "PB13", "按键输入"),
    @("ADS1115", "VDD", "3V3", ""),
    @("ADS1115", "GND", "GND", ""),
    @("ADS1115", "SCL", "PB6 (I2C1_SCL)", "与 MPU6050 共用"),
    @("ADS1115", "SDA", "PB7 (I2C1_SDA)", "与 MPU6050 共用"),
    @("ADS1115", "ADDR", "GND", "地址 0x48"),
    @("ADS1115", "ALRT", "悬空", "当前不用"),
    @("ADS1115", "AIN0", "摇杆2 VRx", ""),
    @("ADS1115", "AIN1", "摇杆2 VRy", ""),
    @("ADS1115", "AIN2", "拨轮1 SIG", ""),
    @("ADS1115", "AIN3", "拨轮2 SIG", ""),
    @("拨轮1", "VCC", "3V3", ""),
    @("拨轮1", "GND", "GND", ""),
    @("拨轮1", "SIG", "ADS1115 AIN2", "中间滑动端"),
    @("拨轮2", "VCC", "3V3", ""),
    @("拨轮2", "GND", "GND", ""),
    @("拨轮2", "SIG", "ADS1115 AIN3", "中间滑动端"),
    @("MPU6050", "VCC", "3V3", "整块建议跑 3.3V"),
    @("MPU6050", "GND", "GND", ""),
    @("MPU6050", "SCL", "PB6 (I2C1_SCL)", "与 ADS1115 共用"),
    @("MPU6050", "SDA", "PB7 (I2C1_SDA)", "与 ADS1115 共用"),
    @("MPU6050", "INT", "PA8", "外部中断"),
    @("MPU6050", "AD0", "GND", "固定地址 0x68"),
    @("EC11 模块", "VCC", "3V3", ""),
    @("EC11 模块", "GND", "GND", ""),
    @("EC11 模块", "A", "PB4 (TIM3_CH1)", "编码器 A 相"),
    @("EC11 模块", "B", "PB5 (TIM3_CH2)", "编码器 B 相"),
    @("EC11 模块", "C", "GND", "公共端；当前无按键"),
    @("MiniMP3", "VCC", "3V3", "优先 3.3V，避免 5V 串口电平风险"),
    @("MiniMP3", "GND", "GND", ""),
    @("MiniMP3", "RX", "PB10 (USART3_TX)", "MCU -> MP3"),
    @("MiniMP3", "TX", "PB11 (USART3_RX)", "MP3 -> MCU"),
    @("MiniMP3", "BUSY", "PB12", "忙状态输入"),
    @("MiniMP3", "SPK+ / SPK-", "扬声器两端", "不直接接 MCU"),
    @("JDY-40", "VCC", "3V3", "必须 3.3V"),
    @("JDY-40", "GND", "GND", ""),
    @("JDY-40", "RXD", "PA9 (USART1_TX)", "最小接法"),
    @("JDY-40", "TXD", "PA10 (USART1_RX)", "最小接法"),
    @("JDY-40", "SET", "3V3", "默认透明传输，不占 GPIO"),
    @("JDY-40", "CS", "GND", "默认常开，不占 GPIO"),
    @("JDY-40", "GPIO1~GPIO8", "不接", "当前不用"),
    @("按钮1", "一端", "PB8", "GPIO 输入，上拉"),
    @("按钮1", "另一端", "GND", "按下为低"),
    @("按钮2", "一端", "PB9", "GPIO 输入，上拉"),
    @("按钮2", "另一端", "GND", "按下为低"),
    @("按钮3", "一端", "PB14", "GPIO 输入，上拉"),
    @("按钮3", "另一端", "GND", "按下为低"),
    @("按钮4", "一端", "PB15", "GPIO 输入，上拉"),
    @("按钮4", "另一端", "GND", "按下为低"),
    @("三档开关1", "中间公共端", "GND", "推荐接法"),
    @("三档开关1", "左端", "PA11", "GPIO 输入，上拉"),
    @("三档开关1", "右端", "PA12", "GPIO 输入，上拉"),
    @("三档开关2", "中间公共端", "GND", "推荐接法"),
    @("三档开关2", "左端", "PA15", "GPIO 输入，上拉；需关闭 JTAG 保留 SWD"),
    @("三档开关2", "右端", "PB3", "GPIO 输入，上拉；需关闭 JTAG 保留 SWD")
)

$row = 14
foreach ($r in $signalRows) {
    Add-Row4 $ops $row $r
    $row++
}

Add-Section $ops 87 "预留/说明"
Add-Headers $ops 88

$noteRows = @(
    @("PA0", "BAT_SENSE", "预留", "建议后续做电池电压检测，经分压后接入"),
    @("PA13/PA14", "SWDIO/SWCLK", "保留", "调试下载接口，不接别的"),
    @("NRST", "复位", "保留", "建议保留测试点"),
    @("三档开关状态判定", "左档/中档/右档", "左0右1 / 左1右1 / 左1右0", "common -> GND，两侧输入开上拉"),
    @("供电提醒", "3.3V 负载", "需后续实测", "若系统板 3V3 带不动全部外设，需独立 3.3V 稳压模块")
)

$row = 89
foreach ($r in $noteRows) {
    Add-Row4 $ops $row $r
    $row++
}

Add-StyleOp $ops "/Sheet1/col[A]" @{ width = 18 }
Add-StyleOp $ops "/Sheet1/col[B]" @{ width = 18 }
Add-StyleOp $ops "/Sheet1/col[C]" @{ width = 28 }
Add-StyleOp $ops "/Sheet1/col[D]" @{ width = 42 }
Add-StyleOp $ops "/Sheet1" @{ freeze = "A4" }

$json = $ops | ConvertTo-Json -Depth 6
[System.IO.File]::WriteAllText($jsonPath, $json, $utf8)

officecli batch $file --input $jsonPath --json | Out-Null
officecli validate $file
officecli view $file issues

Remove-Item -Force $jsonPath
