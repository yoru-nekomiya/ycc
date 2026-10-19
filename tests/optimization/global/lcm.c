void assert(long expected, long actual, char* desc);

int test(int a, int b, int c){
  int d;
  if(c < 10){
    d = a+b+c;
  } else {
    d = a-b-c;
  }
  d = a+b+d;
  return d;
}

int main(){
  assert(9, test(1,2,3), "test(1,2,3)");
  return 0;
}
