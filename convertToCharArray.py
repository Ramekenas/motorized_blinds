#!/bin/python

inputFile = "index.html"
outputFile = "HTML.h"

# read in the file
with open(inputFile, 'r') as f:
    read_data = f.read()

#convert
out_data=""
for char in read_data:
    out_data+=f"{hex(ord(char))}"
    out_data+=f","
    #print(hex(ord(char)),end='');
    #print(',',end='');

out_data = "const char webPage[]="+"{"+out_data[:-1]+"};"
#print(out_data)

# write out the file 
with open(outputFile, 'w') as f:
    f.write(out_data)
