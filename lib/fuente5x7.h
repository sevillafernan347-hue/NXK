#ifndef NXK_FUENTE5X7_H
#define NXK_FUENTE5X7_H
/* Matrices alfanumericas creadas para esta interfaz: cinco filas de tres
 * pixeles, centradas en la celda de 5x7. No se importo un archivo de fuente. */
static const unsigned char letras[36][5]={
 {7,5,5,5,7},{2,6,2,2,7},{6,1,2,4,7},{6,1,2,1,6},{5,5,7,1,1},
 {7,4,6,1,6},{3,4,7,5,7},{7,1,2,2,2},{7,5,7,5,7},{7,5,7,1,6},
 {2,5,7,5,5},{6,5,6,5,6},{3,4,4,4,3},{6,5,5,5,6},{7,4,6,4,7},
 {7,4,6,4,4},{3,4,5,5,3},{5,5,7,5,5},{7,2,2,2,7},{1,1,1,5,2},
 {5,5,6,5,5},{4,4,4,4,7},{5,7,7,5,5},{5,7,7,7,5},{3,5,5,5,3},
 {6,5,6,4,4},{3,5,5,7,3},{6,5,6,5,5},{3,4,2,1,6},{7,2,2,2,2},
 {5,5,5,5,7},{5,5,5,5,2},{5,5,7,7,5},{5,5,2,5,5},{5,5,2,2,2},
 {7,1,2,4,7}
};
static unsigned nxk_glifo_fila(char c,unsigned y) {
    if (c>='a' && c<='z') c-=32;
    if (c>='0' && c<='9')
        return y>0 && y<6 ? (unsigned)letras[c-'0'][y-1]<<1 : 0;
    if (c>='A' && c<='Z')
        return y>0 && y<6 ? (unsigned)letras[10+c-'A'][y-1]<<1 : 0;
    switch (c) {
      case ' ':return 0;
      case '.':return y==6?4:0;
      case ',':return y==5?4:y==6?8:0;
      case ':':return y==2 || y==5?4:0;
      case ';':return y==2 || y==5?4:y==6?8:0;
      case '-':return y==3?14:0;
      case '_':return y==6?31:0;
      case '=':return y==2 || y==4?31:0;
      case '+':return y==3?31:y>0 && y<6?4:0;
      case '/':return 1u<<(y*4/6);
      case '\\':return 16u>>(y*4/6);
      case '|':return 4;
      case '>':return 16u>>(y<4?y:6-y);
      case '<':return 1u<<(y<4?y:6-y);
      case '[':return y==0 || y==6?14:8;
      case ']':return y==0 || y==6?14:2;
      case '(':return y==0 || y==6?2:4;
      case ')':return y==0 || y==6?8:4;
      case '!':return y<4 || y==6?4:0;
      case '"':return y<2?10:0;
      case '\'':return y<2?4:0;
      default:return y==0 || y==6?31:17;
    }
}
#endif
