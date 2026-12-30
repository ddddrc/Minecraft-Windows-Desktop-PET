



namespace UniFont {
bool Init();                  
int  Adv(unsigned cp);        

bool Pixels(unsigned cp, const uint8_t*& rows, int& w);


void Blit(unsigned cp, uint8_t* dst, int stride, int ox, int oy, int scale,
          uint8_t r, uint8_t g, uint8_t b);
}
