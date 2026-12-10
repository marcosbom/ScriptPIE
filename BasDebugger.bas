Attribute VB_Name = "BasDebugger"
Option Explicit
Private Const PROCESS_ALL_ACCESS = &H1F0FFF
Private Const PROCESS_VM_READ As Long = &H10
Private Const PROCESS_QUERY_INFORMATION = &H400

Private Declare Function GetWindowThreadProcessId Lib "user32" (ByVal hWnd As Long, lpdwProcessId As Long) As Long
Private Declare Function OpenProcess Lib "kernel32" (ByVal dwDesiredAccess As Long, ByVal bInheritHandle As Long, ByVal dwProcessId As Long) As Long
Private Declare Function WriteProcessMemory Lib "kernel32" (ByVal hProcess As Long, ByVal lpBaseAddress As Any, lpBuffer As Any, ByVal nSize As Long, lpNumberOfBytesWritten As Long) As Long
Private Declare Function CloseHandle Lib "kernel32" (ByVal hObject As Long) As Long
Private Declare Function ReadProcessMem Lib "kernel32" Alias "ReadProcessMemory" (ByVal hProcess As Long, ByVal lpBaseAddress As Any, ByRef lpBuffer As Any, ByVal nSize As Long, lpNumberOfBytesWritten As Long) As Long
Private Declare Function FindWindow Lib "user32" Alias "FindWindowA" (ByVal Classname As String, ByVal WindowName As String) As Long
Private Declare Function GetWindowRect Lib "user32" (ByVal hWnd As Long, lpRect As RECT) As Long

Type RECT
Left As Long
Top As Long
Right As Long
Bottom As Long
End Type

Enum Position
PosLeft
PosTop
PosRight
PosBottom
End Enum

Type MEMORY_BASIC_INFORMATION ' 28 bytes
    BaseAddress As Long
    AllocationBase As Long
    AllocationProtect As MEM_Protect
    RegionSize As Long
    State As MEM_State
    Protect As MEM_Protect
    lType As MEM_Type
End Type

Public Enum MEM_Protect
EXECUTE = &H10
EXECUTE_READ = &H20
EXECUTE_READWRITE = &H40
EXECUTE_WRITECOPY = &H80
NOACCESS = &H1
READ_ONLY = &H2
READWRITE = &H4
WRITECOPY = &H8
GUARD = &H100
NOCACHE = &H200
WRITECOMBINE = &H400
ANYREAD = &H66
ANYWRITE = &HCC
End Enum

Public Enum MEM_State
MEM_COMMIT = &H1000
MEM_FREE = &H10000
MEM_RESERVE = &H2000
End Enum

Public Enum MEM_Type
MEM_NULL = 0
MEM_MAPPED = &H40000
MEM_PRIVATE = &H20000
MEM_IMAGE = &H1000000
End Enum

Public nMemoryRegionsData() As MEMORY_BASIC_INFORMATION
Public nFindMemoryData() As Long
Public nFinalAddressPointer As Long

'Const MEM_PRIVATE& = &H20000
'Const MEM_COMMIT& = &H1000

Declare Function VirtualQueryEx Lib "kernel32" (ByVal hProcess As Long, ByVal lpAddress As Long, lpBuffer As MEMORY_BASIC_INFORMATION, ByVal dwLength As Long) As Long


Function GetValidText(ByVal nProcess As Long, ByVal nStartAddress As Long, ByVal nLen As Long) As String
Dim I As Long
Dim Last_I As Long
Dim nStrBuffer1 As String
Dim nStrBuffer2 As String

Dim phandle As Long
Dim nBuffer() As Byte

Dim Alpha_Case_Count As Long

phandle = OpenProcess(PROCESS_ALL_ACCESS, False, nProcess)

If (phandle = 0) Then
GetValidText = vbNullString
Exit Function
End If

ReDim nBuffer(0 To (nLen - 1))

ReadProcessMem phandle, nStartAddress, nBuffer(0), nLen, 0&

CloseHandle phandle

nStrBuffer1 = vbNullString
nStrBuffer2 = vbNullString
Alpha_Case_Count = 0

For I = 0 To (nLen - 1)
    Select Case nBuffer(I)
    Case 65 To 90
    nStrBuffer1 = nStrBuffer1 & Chr$(nBuffer(I))
    Alpha_Case_Count = Alpha_Case_Count + 1
    Case 48 To 57
    nStrBuffer1 = nStrBuffer1 & Chr$(nBuffer(I))
    Case 97 To 122
    nStrBuffer1 = nStrBuffer1 & Chr$(nBuffer(I))
    Alpha_Case_Count = Alpha_Case_Count + 1
    Case 46, 45, 40, 41, 44
    nStrBuffer1 = nStrBuffer1 & Chr$(nBuffer(I))
    Case 32
    nStrBuffer1 = nStrBuffer1 & Space$(1)
    Alpha_Case_Count = Alpha_Case_Count + 1
    Case 0
        
        If (Alpha_Case_Count > 3) Then
        nStrBuffer2 = nStrBuffer2 & nStrBuffer1 & ";"
        End If
        
    nStrBuffer1 = vbNullString
    Alpha_Case_Count = 0
    
    Case Else
    nStrBuffer1 = vbNullString
    Alpha_Case_Count = 0
    End Select
Next I

GetValidText = nStrBuffer2
End Function
Function DumpMemoryProcess(nProcess As Long) As Variant
Dim phandle As Long
Dim nBuffer() As Byte
Dim nDump() As Byte
Dim nSize As Long
Dim nCount As Long
Dim I As Long, J As Long

Call GetTotalCommittedMemory(nProcess)
phandle = OpenProcess(PROCESS_ALL_ACCESS, False, nProcess)

If (phandle = 0) Then
Erase DumpMemoryProcess
Exit Function
End If

nCount = 0
Erase nDump

For I = LBound(nMemoryRegionsData()) To UBound(nMemoryRegionsData())
    If nMemoryRegionsData(I).State = MEM_COMMIT And nMemoryRegionsData(I).lType = MEM_IMAGE And _
    nMemoryRegionsData(I).AllocationProtect = EXECUTE_WRITECOPY And nMemoryRegionsData(I).BaseAddress < &H70000000 And _
    (nMemoryRegionsData(I).Protect = READ_ONLY Or nMemoryRegionsData(I).Protect = EXECUTE_READ) Then
    nSize = 0
    
    If nCount = 0 Then
    Debug.Print Hex$(nMemoryRegionsData(I).BaseAddress)
    End If
    
    ReDim nBuffer(nMemoryRegionsData(I).RegionSize)
    ReadProcessMem phandle, nMemoryRegionsData(I).BaseAddress, nBuffer(0), nMemoryRegionsData(I).RegionSize, nSize
    
        If nSize > 0 Then
        ReDim Preserve nDump(0 To (nCount + nSize))
    
        For J = 0 To nSize - 1
        nDump(nCount + J) = nBuffer(J)
        Next J
    
        nCount = nCount + nSize
        End If
    End If
Next I

CloseHandle phandle
DumpMemoryProcess = nDump()
End Function

Public Function FindMemoryLong(nProcessId As Long, nBaseAdress As Long, ByVal nValue As Long, Optional nBigEndian As Boolean) As Long
Dim hProcess As Long
Dim mi As MEMORY_BASIC_INFORMATION
Dim pAddr As Long
Dim dwTotalCommit As Long
Dim ret As Long
Dim miLen As Long

Dim nBuffer() As Byte
Dim nSize As Long
Dim I As Long
Dim nCount As Long

Dim nSource As BYTE_LONG
Dim nFind_What As LONG_BYTE

If nBigEndian Then
nValue = BigEndian(nValue)
End If

nSource.L1 = nValue
LSet nFind_What = nSource

miLen = Len(mi)
dwTotalCommit = 0
pAddr = nBaseAdress
nSize = 0

hProcess = OpenProcess(PROCESS_ALL_ACCESS, 0, nProcessId)
ret = VirtualQueryEx(hProcess, pAddr, mi, miLen)

ReDim nBuffer(mi.RegionSize)
ReadProcessMem hProcess, mi.BaseAddress, nBuffer(0), mi.RegionSize, nSize

nCount = 0
ReDim nFindMemoryData(nCount)

If nSize > 0 Then
    For I = 0 To (nSize - 5)
        If (nBuffer(I) = nFind_What.B1) And (nBuffer(I + 1) = nFind_What.B2) And (nBuffer(I + 2) = nFind_What.B3) And (nBuffer(I + 3) = nFind_What.B4) Then
        
        ReDim Preserve nFindMemoryData(0 To nCount)
        nFindMemoryData(nCount) = mi.BaseAddress + I
        nCount = nCount + 1
        End If
    Next I
End If

FindMemoryLong = nCount
CloseHandle hProcess
End Function

Public Function FindMemoryByte(nProcessId As Long, nBaseAdress As Long, ByVal nValue As Long) As Long
Dim hProcess As Long
Dim mi As MEMORY_BASIC_INFORMATION
Dim pAddr As Long
Dim dwTotalCommit As Long
Dim ret As Long
Dim miLen As Long

Dim nBuffer() As Byte
Dim nSize As Long
Dim I As Long
Dim nCount As Long

Dim nFind_What As Byte

nFind_What = nValue

miLen = Len(mi)
dwTotalCommit = 0
pAddr = nBaseAdress
nSize = 0

hProcess = OpenProcess(PROCESS_ALL_ACCESS, 0, nProcessId)
ret = VirtualQueryEx(hProcess, pAddr, mi, miLen)

ReDim nBuffer(mi.RegionSize)
ReadProcessMem hProcess, mi.BaseAddress, nBuffer(0), mi.RegionSize, nSize

nCount = 0
ReDim nFindMemoryData(nCount)

If nSize > 0 Then
    For I = 0 To nSize
        If nBuffer(I) = nFind_What Then
        
        ReDim Preserve nFindMemoryData(0 To nCount)
        nFindMemoryData(nCount) = mi.BaseAddress + I
        nCount = nCount + 1
        End If
    Next I
End If

FindMemoryByte = nCount
CloseHandle hProcess
End Function
Function FindMemoryString(ByVal nProcess As Long, ByVal nSizeString As Long, ByVal nUnicode As Boolean, Optional ByVal nValChars As String) As String
Dim phandle As Long
Dim nBuffer() As Byte
Dim nSize As Long
Dim I As Long, J As Long, L As Long, K As Long
Dim nBuffer2 As String

Call GetTotalCommittedMemory(nProcess)
phandle = OpenProcess(PROCESS_ALL_ACCESS, False, nProcess)

If (phandle = 0) Then
FindMemoryString = vbNullString
Exit Function
End If

nSizeString = nSizeString * IIf(nUnicode, 2, 1)

If Len(nValChars) = 0 Then
    nValChars = vbNullString
    For I = 32 To 126
    nValChars = nValChars & Chr$(I)
    Next I
End If

For I = LBound(nMemoryRegionsData()) To UBound(nMemoryRegionsData())
    If nMemoryRegionsData(I).State = MEM_COMMIT Then
    nSize = 0
    
    ReDim nBuffer(nMemoryRegionsData(I).RegionSize)
    ReadProcessMem phandle, nMemoryRegionsData(I).BaseAddress, nBuffer(0), nMemoryRegionsData(I).RegionSize, nSize
    
        If nSize > 0 Then
        
        For K = 0 To IIf(nUnicode, 1, 0)
        nBuffer2 = vbNullString
        
        For J = 0 To (nSize - 1 - nSizeString)
            For L = 0 To nSizeString - 1 Step IIf(nUnicode, 2, 1)
                If InStr(1, nValChars, Chr$(nBuffer(J + L)), vbBinaryCompare) = 0 Then
                nBuffer2 = vbNullString
                Exit For
                Else
                nBuffer2 = nBuffer2 & Chr$(nBuffer(J + L))
                End If
            Next L
            
            If L = nSizeString Then
                If nBuffer(J + L) = 0 Then 'And nBuffer(DEC(J, IIf(nUnicode, 2, 1))) = 0 Then
                'Debug.Print nBuffer(J - 2) & nBuffer(J - 1) & nBuffer(J)
                FindMemoryString = nBuffer2
                Exit Function
                'Debug.Print nBuffer2
                End If
            
            J = J + L
            nBuffer2 = vbNullString
            End If
        Next J
        Next K
        
        End If
    End If
Next I

CloseHandle phandle
FindMemoryString = nBuffer2
End Function

Public Function GetTotalCommittedMemory(ByVal ProcessID As Long, Optional ByVal nStart As Long) As Long
Dim hProcess As Long
Dim mi As MEMORY_BASIC_INFORMATION
Dim pAddr As Long
Dim dwTotalCommit As Long
Dim ret As Long
Dim miLen As Long
Dim nCount As Long

miLen = Len(mi)
dwTotalCommit = 0
pAddr = nStart

hProcess = OpenProcess(PROCESS_ALL_ACCESS, 0, ProcessID)
ret = VirtualQueryEx(hProcess, pAddr, mi, miLen)

nCount = 0
ReDim nMemoryRegionsData(nCount)

Do While (ret = miLen)
    If mi.State = MEM_COMMIT Then
    dwTotalCommit = dwTotalCommit + mi.RegionSize
    End If

ReDim Preserve nMemoryRegionsData(0 To nCount)
nMemoryRegionsData(nCount) = mi
nCount = nCount + 1

pAddr = mi.BaseAddress + mi.RegionSize
ret = VirtualQueryEx(hProcess, pAddr, mi, miLen)
Loop

GetTotalCommittedMemory = dwTotalCommit
CloseHandle hProcess
End Function



Function GetWindowPos(ByVal nTitle As String, nPos As Position) As Long
Dim hWnd As Long
Dim pId As Long
Dim R As RECT

hWnd = FindWindow(vbNullString, nTitle)

If (hWnd = 0) Then
GetWindowPos = -1
Exit Function
End If

If nPos = PosLeft Then
Call GetWindowRect(hWnd, R)
GetWindowPos = R.Left
End If

If nPos = PosTop Then
Call GetWindowRect(hWnd, R)
GetWindowPos = R.Top
End If

If nPos = PosBottom Then
Call GetWindowRect(hWnd, R)
GetWindowPos = R.Bottom
End If

If nPos = PosRight Then
Call GetWindowRect(hWnd, R)
GetWindowPos = R.Right
End If
End Function





Public Sub WriteAByte(pId As Long, address As Long, value As Byte)
Dim phandle As Long

phandle = OpenProcess(PROCESS_ALL_ACCESS, False, pId)

If (phandle = 0) Then
Exit Sub
End If

WriteProcessMemory phandle, address, value, 1, 0&

CloseHandle phandle
End Sub

Public Sub WriteALong(pId As Long, address As Long, value As Long)
Dim phandle As Long

phandle = OpenProcess(PROCESS_ALL_ACCESS, False, pId)

If (phandle = 0) Then
Exit Sub
End If

WriteProcessMemory phandle, address, value, 4, 0&

CloseHandle phandle
End Sub

Public Sub WriteAArray(pId As Long, address As Long, value() As Byte, nLen As Long)
Dim phandle As Long

phandle = OpenProcess(PROCESS_ALL_ACCESS, False, pId)

If (phandle = 0) Then
Exit Sub
End If

WriteProcessMemory phandle, address, value(0), nLen, 0&

CloseHandle phandle
End Sub

Public Function ReadALong(ByVal pId As Long, ByVal address As Long) As Long
Dim phandle As Long
Dim nBuffer As Long

phandle = OpenProcess(PROCESS_ALL_ACCESS, False, pId)

If (phandle = 0) Then
ReadALong = 0
Exit Function
End If

ReadProcessMem phandle, address, nBuffer, 4, 0&

CloseHandle phandle

ReadALong = nBuffer
End Function




Public Function ReadASingle(ByVal pId As Long, ByVal address As Long) As Single
Dim phandle As Long
Dim nBuffer As Single

phandle = OpenProcess(PROCESS_ALL_ACCESS, False, pId)

If (phandle = 0) Then
ReadASingle = 0
Exit Function
End If

ReadProcessMem phandle, address, nBuffer, 4, 0&

CloseHandle phandle

'Sinal = 1 - 2 * ((nBuffer And &H80000000) \ 2 ^ 31 * -1)
'Mantissa = 1 + (nBuffer And &H7FFFFF) * (2 ^ -23)
'Expoente = 2 ^ (((nBuffer And &H7FFFFFFF) \ 2 ^ 23) - 127)

'ReadASingle = Mantissa * Expoente * Sinal
ReadASingle = nBuffer
End Function

Public Sub WriteASingle(ByVal pId As Long, ByVal address As Long, ByVal value As Single)
Dim phandle As Long

phandle = OpenProcess(PROCESS_ALL_ACCESS, False, pId)

If (phandle = 0) Then
Exit Sub
End If

WriteProcessMemory phandle, address, value, 4, 0&

CloseHandle phandle
End Sub
Public Function ReadAString(ByVal pId As Long, ByVal address As Long, nLen As Long, Optional nUnicode As Boolean = False) As String
Dim phandle As Long
Dim I As Long
Dim nCount As Long

If nUnicode = False Then
ReDim nBuffer(0 To (nLen - 1)) As Byte
Else
ReDim nBuffer(0 To (nLen * 2 - 1)) As Byte
End If

phandle = OpenProcess(PROCESS_ALL_ACCESS, False, pId)

If (phandle = 0) Then
ReadAString = 0
Exit Function
End If

ReadProcessMem phandle, address, nBuffer(0), nLen, 0&

CloseHandle phandle

If nUnicode = True Then
nCount = 0

    For I = 0 To (nLen * 2 - 1) Step 2
    nBuffer(nCount) = nBuffer(I)
    nCount = nCount + 1
    Next I
End If

ReadAString = StripNull(StrConv(nBuffer(), vbUnicode))
End Function
Public Function PointerALong(ByVal pId As Long, ByVal address As Long, nPointers As Byte, Optional OffSet1 As Long, Optional OffSet2 As Long, Optional OffSet3 As Long, Optional OffSet4 As Long, Optional OffSet5 As Long, Optional OffSet6 As Long, Optional OffSet7 As Long, Optional OffSet8 As Long, Optional OffSet9 As Long) As Long
Dim phandle As Long
Dim nBuffer As Long
Dim final_address As Long
Dim I As Long

Dim nBytesWrites As Long

Dim Offset(1 To 9) As Long

If (nPointers = 0) Or (nPointers > 9) Then
PointerALong = -2147483647
Exit Function
End If

Offset(1) = OffSet1
Offset(2) = OffSet2
Offset(3) = OffSet3
Offset(4) = OffSet4
Offset(5) = OffSet5
Offset(6) = OffSet6
Offset(7) = OffSet7
Offset(8) = OffSet8
Offset(9) = OffSet9

phandle = OpenProcess(PROCESS_ALL_ACCESS, False, pId)

If (phandle = 0) Then
PointerALong = -2147483647
Exit Function
End If

ReadProcessMem phandle, address, nBuffer, 4, nBytesWrites
If nBytesWrites <> 4 Then GoTo nError

For I = 1 To nPointers - 1
nBuffer = nBuffer + Offset(I)
ReadProcessMem phandle, nBuffer, nBuffer, 4, nBytesWrites
If nBytesWrites <> 4 Then GoTo nError
Next I

final_address = nBuffer + Offset(I)
nBuffer = 0

ReadProcessMem phandle, final_address, nBuffer, 4, nBytesWrites

If nBytesWrites <> 4 Then GoTo nError

nFinalAddressPointer = final_address
PointerALong = nBuffer

nResume:
CloseHandle phandle
Exit Function

nError:
PointerALong = -2147483647
GoTo nResume
End Function

Public Function PointerAByte(ByVal pId As Long, ByVal address As Long, nPointers As Byte, Optional OffSet1 As Long, Optional OffSet2 As Long, Optional OffSet3 As Long, Optional OffSet4 As Long, Optional OffSet5 As Long, Optional OffSet6 As Long, Optional OffSet7 As Long, Optional OffSet8 As Long, Optional OffSet9 As Long) As Long
Dim phandle As Long
Dim nBuffer As Long
Dim final_address As Long
Dim I As Long

Dim nBytesWrites As Long

Dim Offset(1 To 9) As Long

If (nPointers = 0) Or (nPointers > 9) Then
PointerAByte = 255
Exit Function
End If

Offset(1) = OffSet1
Offset(2) = OffSet2
Offset(3) = OffSet3
Offset(4) = OffSet4
Offset(5) = OffSet5
Offset(6) = OffSet6
Offset(7) = OffSet7
Offset(8) = OffSet8
Offset(9) = OffSet9

phandle = OpenProcess(PROCESS_ALL_ACCESS, False, pId)

If (phandle = 0) Then
PointerAByte = 255
Exit Function
End If

ReadProcessMem phandle, address, nBuffer, 4, nBytesWrites
If nBytesWrites <> 4 Then GoTo nError

For I = 1 To nPointers - 1
nBuffer = nBuffer + Offset(I)
ReadProcessMem phandle, nBuffer, nBuffer, 4, nBytesWrites
If nBytesWrites <> 4 Then GoTo nError
Next I

final_address = nBuffer + Offset(I)
nBuffer = 0

ReadProcessMem phandle, final_address, nBuffer, 1, nBytesWrites

If nBytesWrites <> 1 Then GoTo nError

nFinalAddressPointer = final_address
PointerAByte = nBuffer And &HFF

nResume:
CloseHandle phandle
Exit Function

nError:
PointerAByte = 255
GoTo nResume
End Function
Public Function PointerAString(ByVal pId As Long, ByVal address As Long, nLen As Long, nPointers As Byte, Optional OffSet1 As Long, Optional OffSet2 As Long, Optional OffSet3 As Long, Optional OffSet4 As Long, Optional OffSet5 As Long, Optional OffSet6 As Long, Optional OffSet7 As Long, Optional OffSet8 As Long, Optional OffSet9 As Long, Optional nUnicode As Boolean = False) As String
Dim phandle As Long
Dim nBuffer As Long
Dim final_address As Long
Dim I As Long
Dim nCount As Long

Dim nBytesWrites As Long

Dim Offset(1 To 9) As Long

If (nPointers = 0) Or (nPointers > 9) Then
PointerAString = vbNullString
Exit Function
End If

Offset(1) = OffSet1
Offset(2) = OffSet2
Offset(3) = OffSet3
Offset(4) = OffSet4
Offset(5) = OffSet5
Offset(6) = OffSet6
Offset(7) = OffSet7
Offset(8) = OffSet8
Offset(9) = OffSet9

phandle = OpenProcess(PROCESS_ALL_ACCESS, False, pId)

If (phandle = 0) Then
PointerAString = vbNullString
Exit Function
End If

ReadProcessMem phandle, address, nBuffer, 4, nBytesWrites
If nBytesWrites <> 4 Then GoTo nError

For I = 1 To nPointers - 1
nBuffer = nBuffer + Offset(I)
ReadProcessMem phandle, nBuffer, nBuffer, 4, nBytesWrites
If nBytesWrites <> 4 Then GoTo nError
Next I

final_address = nBuffer + Offset(I)
nBuffer = 0

If nUnicode = True Then
ReDim nString(0 To (nLen * 2 - 1)) As Byte
ReadProcessMem phandle, final_address, nString(0), nLen * 2, nBytesWrites

If nBytesWrites < 1 Then GoTo nError
nCount = 0

    For I = 0 To (nLen * 2 - 1) Step 2
    nString(nCount) = nString(I)
    nCount = nCount + 1
    Next I

Else
ReDim nString(0 To (nLen - 1)) As Byte
ReadProcessMem phandle, final_address, nString(0), nLen, nBytesWrites

If nBytesWrites < 1 Then GoTo nError
End If

nFinalAddressPointer = final_address
PointerAString = StripNull(StrConv(nString(), vbUnicode))

nResume:
CloseHandle phandle
Exit Function

nError:
PointerAString = vbNullString
GoTo nResume
End Function

Public Function ReadAByte(ByVal pId As Long, ByVal address As Long) As Byte
Dim phandle As Long
Dim nBuffer As Byte

phandle = OpenProcess(PROCESS_ALL_ACCESS, False, pId)

If (phandle = 0) Then
ReadAByte = 0
Exit Function
End If

ReadProcessMem phandle, address, nBuffer, 1, 0&

CloseHandle phandle

ReadAByte = nBuffer
End Function
