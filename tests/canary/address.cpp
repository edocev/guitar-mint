int main(int argc, char**)
{
    int* volatile data = new int[4]{};
    delete[] data;
    return data[argc]; // use after free
}
