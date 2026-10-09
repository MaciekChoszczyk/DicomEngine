#include "DicomEngine.h"
#include "DicomLoader.h"
#include "denoiser/OptixDenoiserWrapper.h"
#include <gdcmTrace.h>
#include <iostream>
#include <exception>




int main() {
	gdcm::Trace::WarningOff();

	try {

		DicomEngine engine;
		engine.run();

	}
	catch (const std::exception& e) {
		std::cerr << "Engine error: " << e.what() << '\n';
		return EXIT_FAILURE;
	}

	return EXIT_SUCCESS;
}