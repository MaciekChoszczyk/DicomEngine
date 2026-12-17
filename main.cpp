#include "DicomEngine.h"
#include "openxr/OpenXRContext.h"

#include <gdcmTrace.h>
#include <iostream>
#include <exception>

int main() {
	gdcm::Trace::WarningOff();

	try {

		OpenXRContext xrContext;
		if (!xrContext.Initialize()) {
			std::cerr << "OpenXR init failed\n";
		}

		DicomEngine engine;
		engine.run();

	}
	catch (const std::exception& e) {
		std::cerr << "Engine error: " << e.what() << '\n';
		return EXIT_FAILURE;
	}

	return EXIT_SUCCESS;
}