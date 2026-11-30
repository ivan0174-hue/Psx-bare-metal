/* PSXPi - piccoli simboli richiesti dalla toolchain Linux usata per compilare */
#include <stdlib.h>

/* libgcc (outline atomics) interroga le capacita' della CPU tramite getauxval:
   in bare metal non c'e' il vettore ausiliario, quindi nessuna estensione LSE. */
unsigned long __getauxval (unsigned long type) { (void) type; return 0; }
unsigned long getauxval (unsigned long type) __attribute__ ((weak, alias ("__getauxval")));

/* nessuna eccezione C++ viene mai lanciata */
void _Unwind_Resume (void *p) { (void) p; abort (); }
