#include "print.h"
#include "config.h"  // cfg.printer

#include <winbase.h>
#include <wingdi.h>
#include <winspool.h>

#define dont_debug_printer

#if CYGWIN_VERSION_API_MINOR < 74
#define use_enum_printers
#endif

#ifdef use_enum_printers
#define PRINFTYPE   4
static PRINTER_INFO_4W * printer_info = null;
#else
#include <w32api/winreg.h>
#include <wchar.h>
static struct printer_info {
  wchar * pPrinterName;
} * printer_info;
static int num = 0;
#endif


/*
  fill printer_info; return number of printers
 */
uint
printer_start_enum(void)
{
#ifdef use_enum_printers
  DWORD size = 0, num = 0;
  BOOL ok;
  ok = EnumPrintersW(PRINTER_ENUM_LOCAL | PRINTER_ENUM_CONNECTIONS,
                     0, PRINFTYPE, (LPBYTE)printer_info, size, &size, &num);
  int err = GetLastError();
  //printf("printers ok %d size %d num %d err %d\n", ok, size, num, err);
  if (!ok && err == ERROR_INSUFFICIENT_BUFFER) {
    printer_info = _realloc(printer_info, size);
    ok = EnumPrintersW(PRINTER_ENUM_LOCAL | PRINTER_ENUM_CONNECTIONS,
                       0, PRINFTYPE, (LPBYTE)printer_info, size, &size, &num);
    //printf("printers ok %d size %d num %d\n", ok, size, num);
  }
  return ok ? num : 0;
#else
  HKEY dev;
  // open registry key to retrieve printers list; the ...\Devices key 
  // may contain some bogus entries in addition to the \PrinterPorts key,
  // so we use the more reliable list
#define PKEY "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\PrinterPorts"
  if (RegOpenKeyW(HKEY_CURRENT_USER, W(PKEY), &dev) != ERROR_SUCCESS)
    return 0;

  DWORD num_subkeys, maxsubkeylen, maxclasslen, maxvaluelen;  // dummy
  DWORD num_values = 0, maxvalnamelen = 0;
  int res =
    RegQueryInfoKeyW(dev, 0, 0, 0, &num_subkeys, &maxsubkeylen, &maxclasslen,
                     &num_values, &maxvalnamelen, &maxvaluelen, 0, 0);
  if (res != ERROR_SUCCESS) {
    RegCloseKey(dev);
    return 0;
  }

  num = num_values;
  printer_info = newn(struct printer_info, num);
  wchar valname[maxvalnamelen + 1];
  for (int i = 0; i < num; i++) {
    DWORD nambuflen = maxvalnamelen + 1;
    res = RegEnumValueW(dev, i, valname, &nambuflen, 0, 0, 0, 0);
    if (res)
      printer_info[i].pPrinterName = wcsdup(W(""));
    else
      printer_info[i].pPrinterName = wcsdup(valname);
  }
  RegCloseKey(dev);
  return num;
#endif
}

wstring
printer_get_name(uint i)
{
#ifdef debug_printer
  printf("Printer %d: %ls\n", i, printer_info[i].pPrinterName);
#endif
#if defined(use_enum_printers) && PRINFTYPE == 1
  return printer_info[i].pName;
#else
  return printer_info[i].pPrinterName;
#endif
}

wstring
printer_get_default(void)
{
#ifdef use_enum_printers
  static wchar dp[99];
  DWORD len = sizeof dp;
  if (GetDefaultPrinterW(dp, &len))
    return dp;
  else
    return W("");
#else
  HKEY win = 0;
  int res = RegOpenKeyW(HKEY_CURRENT_USER, W("SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Windows"), &win);
  if (res != ERROR_SUCCESS)
    return W("");

  DWORD size;
  res = RegQueryValueExW(win, W("Device"), 0, 0, 0, &size);
  if (res != ERROR_SUCCESS) {
    RegCloseKey(win);
    return W("");
  }
  // registry value length is returned in bytes
  int len = size / sizeof(wchar);

static wchar * def = 0;
  if (def)
    free(def);
  def = newn(wchar, len + 1);  // just in case; len may be sufficient
  res = RegQueryValueExW(win, W("Device"), 0, 0, (void *)def, &size);
  RegCloseKey(win);
  if (res != ERROR_SUCCESS) {
    return W("");
  }
  // registry value length is returned in bytes
  len = size / sizeof(wchar);
  // returned registry value is not NUL-terminated
  def[len] = 0;  // [len - 1] may be the actual end, but with NUL already
  //printf("%d/%d <%ls>\n", len, size, def);

  wchar * comma = wcschr(def, ',');
  if (comma)
    *comma = 0;
  return def;
#endif
}

void
printer_finish_enum(void)
{
#ifdef debug_printer
  printf("Default  : %ls\n", printer_get_default());
#endif
#ifdef use_enum_printers
#else
  for (int i = 0; i < num; i++)
    free(printer_info[i].pPrinterName);
  num = 0;
#endif
  free(printer_info);
  printer_info = 0;
}

void
list_printers(void)
{
  wstring defpri = printer_get_default();
  uint num = printer_start_enum();
  for (uint i = 0; i < num; i++)
    if (0 == wcscmp(printer_get_name(i), cfg.printer))
      printf("[7;1m%ls[m\n", printer_get_name(i));
    else if (0 == wcscmp(printer_get_name(i), defpri))
      printf("[7m%ls[m\n", printer_get_name(i));
    else
      printf("%ls\n", printer_get_name(i));
  printer_finish_enum();
}

#ifdef list_printers
// standalone test tool: list printers
//cc -include std.h -Dlist_printers printers.c -lwinspool -o printers
void
main()
{
  list_printers();
}
#endif
