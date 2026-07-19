Fisrt step:

cd /path/to/dplusplus
cp CMakeLists.new.txt CMakeLists.txt

# Build
mkdir -p build && cd build
cmake ..
make -j$(nproc)


Last step:

cd /path/to/dplusplus/packet/sidecar

python3 -m venv venv
source venv/bin/activate

pip install -r requirements.txt

uvicorn main:app --host 127.0.0.1 --port 8787 --workers 1
